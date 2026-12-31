/* Clipboard, primary selection and drag transfers belong to one Wayland
 * loop. Workers own their pipe and bytes. Only the window thread touches
 * offers, hosts and the list of transfers. */
#include "wayland/internal.h"
#include <fcntl.h>
#include <signal.h>

#define WP_TRANSFER_LIMIT 16
#define WP_DROP_MAX (1u << 20)

typedef struct wp_transfer {
    struct wp_transfer *next;
    wp_platform *platform;
    pthread_t thread;
    atomic_bool done;
    int fd;
    window_resource kind;
    char *text;
    size_t len;
    bool drop, strip_crlf;
    portico_window_point position;
} wp_transfer;

/* The cancel event stays readable until all workers have joined. A
 * nonblocking pipe prevents a slow consumer from holding up shutdown. */
static bool transfer(wp_transfer *job) {
    const bool reading = job->kind == WINDOW_FD_PIPE_READ;
    sigset_t mask;
    if (!reading) {
        /* An external receiver can close its pipe at any time. Keep
         * SIGPIPE local to this worker without changing application policy. */
        sigemptyset(&mask);
        sigaddset(&mask, SIGPIPE);
        if (pthread_sigmask(SIG_BLOCK, &mask, nullptr) != 0)
            return false;
    }
    int flags = fcntl(job->fd, F_GETFL);
    if (flags < 0 || fcntl(job->fd, F_SETFL, flags | O_NONBLOCK) < 0)
        return false;
    struct pollfd fds[] = {{.fd = job->platform->transfer_cancel_fd, .events = POLLIN},
                           {.fd = job->fd, .events = reading ? POLLIN : POLLOUT}};
    const int64_t deadline =
        portico_window_now_ns() + (job->drop ? INT64_C(2000000000) : INT64_C(5000000000));
    size_t sent = 0, capacity = 0;
    for (;;) {
        int64_t remaining = deadline - portico_window_now_ns();
        if (remaining <= 0)
            return false;
        int result = poll(fds, 2, (int)((remaining + 999999) / 1000000));
        if (result < 0 && errno == EINTR)
            continue;
        if (result <= 0 || fds[0].revents)
            return false;
        char chunk[16384];
        ssize_t n = reading ? read(job->fd, chunk, sizeof chunk)
                            : write(job->fd, job->text + sent, job->len - sent);
        if (n < 0 && (errno == EINTR || errno == EAGAIN))
            continue;
        if (!reading && n < 0 && errno == EPIPE) {
            /* A blocked SIGPIPE remains pending. Consume the signal from
             * this write before runtime thread teardown can unmask it.
             * SIG_IGN leaves nothing to collect, so never wait here. */
            const struct timespec now = {};
            while (sigtimedwait(&mask, nullptr, &now) < 0 && errno == EINTR) {
            }
            return false;
        }
        if (n <= 0)
            return reading && n == 0;
        if (!reading) {
            sent += (size_t)n;
            if (sent == job->len)
                return true;
            continue;
        }
        /* Deliver complete offers only. A partial path or truncated UTF-8
         * sequence is not a valid substitute on timeout or overflow. */
        if (job->len + (size_t)n > WP_DROP_MAX)
            return false;
        if (job->len + (size_t)n > capacity) {
            capacity = capacity ? capacity * 2 : sizeof chunk;
            char *grown = realloc(job->text, capacity);
            if (!grown)
                return false;
            job->text = grown;
        }
        memcpy(job->text + job->len, chunk, (size_t)n);
        job->len += (size_t)n;
    }
}

static void *run_transfer(void *user) {
    wp_transfer *job = user;
    if (!transfer(job))
        job->len = 0;
    portico_window_fd_close_record(job->fd, job->kind);
    atomic_store_explicit(&job->done, true, memory_order_release);
    wp_wakeup_kick(job->platform);
    return nullptr;
}

static void release_transfer(wp_transfer *job) {
    free(job->text);
    free(job);
}

static bool start_transfer(wp_platform *pl, wp_transfer *job) {
    /* Drain a batch of completed reads in request order. */
    wp_transfer **tail = &pl->transfers;
    unsigned count = 0;
    while (*tail) {
        ++count;
        tail = &(*tail)->next;
    }
    if (pl->wakeup_fd < 0 || count >= WP_TRANSFER_LIMIT)
        return false;
    if (!pl->transfers) {
        pl->transfer_cancel_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (pl->transfer_cancel_fd < 0)
            return false;
    }
    job->platform = pl;
    atomic_init(&job->done, false);
    if (pthread_create(&job->thread, nullptr, run_transfer, job) != 0) {
        if (!pl->transfers)
            close(pl->transfer_cancel_fd);
        return false;
    }
    *tail = job;
    return true;
}

bool wp_transfer_read(wp_platform *pl, int fd, bool drop, bool strip_crlf) {
    wp_transfer *job = calloc(1, sizeof *job);
    if (!job)
        return false;
    job->fd = fd;
    job->kind = WINDOW_FD_PIPE_READ;
    job->drop = drop;
    job->strip_crlf = strip_crlf;
    job->position = pl->dnd_pos;
    if (start_transfer(pl, job))
        return true;
    release_transfer(job);
    return false;
}

void wp_transfer_write(wp_platform *pl, int fd, window_resource kind, const char *text,
                       size_t len) {
    wp_transfer *job = text && len ? calloc(1, sizeof *job) : nullptr;
    if (job) {
        job->fd = fd;
        job->kind = kind;
        job->text = malloc(len);
        if (job->text) {
            memcpy(job->text, text, len);
            job->len = len;
            if (start_transfer(pl, job))
                return;
        }
        release_transfer(job);
    }
    portico_window_fd_close_record(fd, kind);
}

static void deliver(wp_platform *pl, wp_transfer *job) {
    if (job->kind != WINDOW_FD_PIPE_READ)
        return;
    if (job->strip_crlf)
        while (job->len && (job->text[job->len - 1] == '\n' || job->text[job->len - 1] == '\r'))
            --job->len;
    if (job->drop && pl->dnd_job_offer) {
        if (job->len &&
            wl_data_offer_get_version(pl->dnd_job_offer) >= WL_DATA_OFFER_FINISH_SINCE_VERSION)
            wl_data_offer_finish(pl->dnd_job_offer);
        wl_data_offer_destroy(pl->dnd_job_offer);
        pl->dnd_job_offer = nullptr;
    }
    if (!job->len)
        return;
    if (job->drop)
        portico_window__ui_drop(pl->ui, job->text, job->len, job->position);
    else
        portico_window__ui_paste(pl->ui, job->text, job->len);
}

void wp_transfer_drain(wp_platform *pl) {
    wp_transfer **link = &pl->transfers;
    while (*link) {
        wp_transfer *job = *link;
        if (!atomic_load_explicit(&job->done, memory_order_acquire)) {
            link = &job->next;
            continue;
        }
        pthread_join(job->thread, nullptr);
        *link = job->next;
        if (!pl->transfers)
            close(pl->transfer_cancel_fd);
        deliver(pl, job);
        release_transfer(job);
    }
}

void wp_transfer_stop(wp_platform *pl) {
    if (!pl->transfers)
        return;
    const uint64_t one = 1;
    while (write(pl->transfer_cancel_fd, &one, sizeof one) < 0 && errno == EINTR) {
    }
    while (pl->transfers) {
        wp_transfer *job = pl->transfers;
        pl->transfers = job->next;
        pthread_join(job->thread, nullptr);
        release_transfer(job);
    }
    close(pl->transfer_cancel_fd);
}
