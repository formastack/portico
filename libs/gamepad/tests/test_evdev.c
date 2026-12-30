/* A pipe exercises the same nonblocking kernel event decoder without a
 * controller or privileged uinput access. */
#include "../src/internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr);                             \
            return 1;                                                                              \
        }                                                                                          \
    } while (false)

int main(void) {
    int events[2];
    CHECK(pipe2(events, O_NONBLOCK | O_CLOEXEC) == 0);
    portico_gamepad_manager *m = portico_gamepad_open(nullptr);
    CHECK(m);
    m->next_scan_ms = UINT64_MAX;
    pad_slot *slot = pad_connect(m, 100);
    CHECK(slot);
    slot->fd = events[0];
    slot->ranges[ABS_X] = (struct input_absinfo){.minimum = -32768, .maximum = 32767};
    slot->ranges[ABS_Y] = slot->ranges[ABS_X];
    slot->ranges[ABS_Z].maximum = 255;
    struct input_event frame[] = {
        {.type = EV_KEY, .code = BTN_SOUTH, .value = 1},
        {.type = EV_KEY, .code = BTN_SOUTH, .value = 0},
        {.type = EV_KEY, .code = BTN_START, .value = 1},
        {.type = EV_KEY, .code = BTN_TR2, .value = 1},
        {.type = EV_ABS, .code = ABS_HAT0X, .value = -1},
        {.type = EV_ABS, .code = ABS_X, .value = 32767},
        {.type = EV_ABS, .code = ABS_Y, .value = -32768},
        {.type = EV_ABS, .code = ABS_Z, .value = 300},
        {.type = EV_SYN, .code = SYN_REPORT},
    };
    CHECK(write(events[1], frame, sizeof frame) == (ssize_t)sizeof frame);
    portico_gamepad_view view = portico_gamepad_poll(m);
    CHECK(view.count == 1);
    portico_gamepad_state sample = view.states[0];
    CHECK(sample.held == (PORTICO_GAMEPAD_START | PORTICO_GAMEPAD_LEFT));
    CHECK((sample.pressed & sample.released) == PORTICO_GAMEPAD_SOUTH);
    CHECK(sample.left_x == 1 && sample.left_y == 1);
    CHECK(sample.left_trigger == 1 && sample.right_trigger == 1);
    CHECK(sample.right_x == 0 && sample.right_y == 0);
    /* A centred hat does not release the independently held D-pad key. */
    struct input_event duplicate[] = {
        {.type = EV_ABS, .code = ABS_HAT0X, .value = 0},
        {.type = EV_KEY, .code = BTN_DPAD_LEFT, .value = 1},
        {.type = EV_SYN, .code = SYN_REPORT},
    };
    CHECK(write(events[1], duplicate, sizeof duplicate) == (ssize_t)sizeof duplicate);
    view = portico_gamepad_poll(m);
    CHECK(view.count == 1 && view.states[0].held == sample.held);
    CHECK(!view.states[0].pressed && !view.states[0].released);
    /* A read boundary can split one report. Neither half-updated sticks
     * nor a D-pad key changing to the hat representation may leak out. */
    struct input_event partial[] = {
        {.type = EV_KEY, .code = BTN_DPAD_LEFT, .value = 0},
        {.type = EV_ABS, .code = ABS_X, .value = 0},
    };
    CHECK(write(events[1], partial, sizeof partial) == (ssize_t)sizeof partial);
    view = portico_gamepad_poll(m);
    CHECK(view.count == 1 && view.states[0].held == sample.held);
    CHECK(view.states[0].left_x == 1 && view.states[0].left_y == 1);
    CHECK(!view.states[0].pressed && !view.states[0].released);
    struct input_event finish[] = {
        {.type = EV_ABS, .code = ABS_HAT0X, .value = -1},
        {.type = EV_ABS, .code = ABS_Y, .value = 0},
        {.type = EV_SYN, .code = SYN_REPORT},
    };
    CHECK(write(events[1], finish, sizeof finish) == (ssize_t)sizeof finish);
    view = portico_gamepad_poll(m);
    CHECK(view.count == 1 && view.states[0].held == sample.held);
    CHECK(view.states[0].left_x == 0 && view.states[0].left_y == 0);
    CHECK(!view.states[0].pressed && !view.states[0].released);
    /* Edges from multiple complete reports accumulate until one poll. */
    struct input_event tap[] = {
        {.type = EV_ABS, .code = ABS_HAT0X, .value = 0},
        {.type = EV_KEY, .code = BTN_DPAD_UP, .value = 1},
        {.type = EV_KEY, .code = BTN_DPAD_UP, .value = 0},
        {.type = EV_SYN, .code = SYN_REPORT},
        {.type = EV_ABS, .code = ABS_HAT0X, .value = -1},
        {.type = EV_SYN, .code = SYN_REPORT},
    };
    CHECK(write(events[1], tap, sizeof tap) == (ssize_t)sizeof tap);
    view = portico_gamepad_poll(m);
    CHECK(view.count == 1 && view.states[0].held == sample.held);
    CHECK(view.states[0].pressed == (PORTICO_GAMEPAD_LEFT | PORTICO_GAMEPAD_UP));
    CHECK(view.states[0].released == view.states[0].pressed);
    struct input_event lost[] = {
        {.type = EV_SYN, .code = SYN_DROPPED},
        {.type = EV_KEY, .code = BTN_START, .value = 0},
    };
    CHECK(write(events[1], lost, sizeof lost) == (ssize_t)sizeof lost);
    view = portico_gamepad_poll(m);
    CHECK(view.count == 1 && view.states[0].held == sample.held);
    CHECK(!view.states[0].pressed && !view.states[0].released);
    close(events[1]);
    CHECK(!portico_gamepad_poll(m).count);
    CHECK(fcntl(events[0], F_GETFD) < 0 && errno == EBADF);
    portico_gamepad_close(m);
    return 0;
}
