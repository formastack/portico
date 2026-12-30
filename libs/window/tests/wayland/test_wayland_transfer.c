/* Exercise pipe lifetime without a compositor, including an in-process paste
 * that needs both halves of a transfer to run concurrently. */
#include "optics_test.h"
#include "wayland/internal.h"
#include <fcntl.h>
#include <signal.h>

static unsigned pastes, drops;
static char payload[256 * 1024];

void wp_wakeup_kick(void *user) {
    /* Thread teardown may restore the original mask. No transfer may
     * leave SIGPIPE pending when it reports completion. */
    sigset_t pending;
    OT_REQUIRE(sigpending(&pending) == 0 && !sigismember(&pending, SIGPIPE));
    wp_platform *pl = user;
    const uint64_t one = 1;
    OT_REQUIRE(write(pl->wakeup_fd, &one, sizeof one) == sizeof one);
}

static void paste(void *user, const char *text, size_t len) {
    OT_EXPECT(len == sizeof payload && text[0] == 'a' && text[len - 1] == 'a');
    ++pastes;
}

static void drop(void *user, const char *text, size_t len, portico_window_point pos) {
    OT_EXPECT(pos.x == 37 && pos.y == 45);
    OT_EXPECT(len == sizeof payload && text[0] == 'a' && text[len - 1] == 'a');
    ++drops;
}

static void wait_completion(wp_platform *pl) {
    struct pollfd pfd = {.fd = pl->wakeup_fd, .events = POLLIN};
    OT_REQUIRE(poll(&pfd, 1, 2000) == 1);
    uint64_t count;
    OT_REQUIRE(read(pl->wakeup_fd, &count, sizeof count) == sizeof count);
}

static void drain(wp_platform *pl) {
    while (pl->transfers) {
        wait_completion(pl);
        wp_transfer_drain(pl);
    }
}

static void check_order(void *user, const char *text, size_t len) {
    char *expected = user;
    OT_EXPECT(len == 1 && *text == *expected);
    ++*expected;
}

static void start_read(wp_platform *pl, int fd, bool is_drop) {
    portico_window_fd_open_record(fd, WINDOW_FD_PIPE_READ);
    OT_REQUIRE(wp_transfer_read(pl, fd, is_drop, is_drop));
}

static void start_write(wp_platform *pl, int fd) {
    portico_window_fd_open_record(fd, WINDOW_FD_SELECTION_WRITE);
    wp_transfer_write(pl, fd, WINDOW_FD_SELECTION_WRITE, payload, sizeof payload);
}

int main(void) {
    portico_window_ui_host host = {.paste = paste, .drop = drop};
    wp_platform pl = {.ui = &host, .wakeup_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)};
    OT_REQUIRE(pl.wakeup_fd >= 0);
    int fds[2];
    /* Queue both completions before dispatching either callback. */
    char expected = '1';
    host.user = &expected;
    host.paste = check_order;
    for (char byte = '1'; byte <= '2'; ++byte) {
        OT_REQUIRE(pipe(fds) == 0);
        OT_REQUIRE(write(fds[1], &byte, 1) == 1);
        close(fds[1]);
        start_read(&pl, fds[0], false);
        wait_completion(&pl);
    }
    wp_transfer_drain(&pl);
    OT_EXPECT(!pl.transfers && expected == '3');
    host.paste = paste;

    memset(payload, 'a', sizeof payload);
    OT_REQUIRE(pipe(fds) == 0);
    start_read(&pl, fds[0], false);
    start_write(&pl, fds[1]);
    memset(payload, 'b', sizeof payload);
    drain(&pl);
    OT_EXPECT(pastes == 1 && drops == 0);

    memset(payload, 'a', sizeof payload);
    OT_REQUIRE(pipe(fds) == 0);
    pl.dnd_pos = (portico_window_point){37, 45};
    start_read(&pl, fds[0], true);
    pl.dnd_pos = (portico_window_point){80, 90};
    start_write(&pl, fds[1]);
    drain(&pl);
    OT_EXPECT(pastes == 1 && drops == 1);

    /* An oversized offer must not deliver a truncated prefix. */
    static char oversized[(1u << 20) + 1];
    memset(oversized, 'a', sizeof oversized);
    OT_REQUIRE(pipe(fds) == 0);
    start_read(&pl, fds[0], true);
    portico_window_fd_open_record(fds[1], WINDOW_FD_SELECTION_WRITE);
    wp_transfer_write(&pl, fds[1], WINDOW_FD_SELECTION_WRITE, oversized, sizeof oversized);
    drain(&pl);
    OT_EXPECT(pastes == 1 && drops == 1);

    /* A vanished receiver must neither signal the application nor leave
     * the worker waiting for a signal that was ignored. */
    struct sigaction original;
    OT_REQUIRE(sigaction(SIGPIPE, nullptr, &original) == 0);
    for (int ignored = 0; ignored < 2; ++ignored) {
        struct sigaction policy = {.sa_handler = ignored ? SIG_IGN : SIG_DFL};
        sigemptyset(&policy.sa_mask);
        OT_REQUIRE(sigaction(SIGPIPE, &policy, nullptr) == 0);
        OT_REQUIRE(pipe(fds) == 0);
        close(fds[0]);
        start_write(&pl, fds[1]);
        drain(&pl);
        struct sigaction after;
        OT_REQUIRE(sigaction(SIGPIPE, nullptr, &after) == 0);
        OT_EXPECT(after.sa_handler == policy.sa_handler);
    }
    OT_REQUIRE(sigaction(SIGPIPE, &original, nullptr) == 0);

    /* Stop while a partial read is pending and a second pipe has no reader
     * draining it. Both worker descriptors must close before stop returns. */
    int stalled[2];
    OT_REQUIRE(pipe(fds) == 0 && pipe(stalled) == 0);
    OT_REQUIRE(write(fds[1], "partial", 7) == 7);
    start_read(&pl, fds[0], false);
    start_write(&pl, stalled[1]);
    wp_transfer_stop(&pl);
    OT_EXPECT(!pl.transfers);
    OT_EXPECT(fcntl(fds[0], F_GETFD) < 0 && errno == EBADF);
    OT_EXPECT(fcntl(stalled[1], F_GETFD) < 0 && errno == EBADF);
    close(fds[1]);
    close(stalled[0]);
    close(pl.wakeup_fd);
    OT_EXPECT(pastes == 1 && drops == 1);
    return OT_REPORT();
}
