/* Only Linux input devices advertising BTN_GAMEPAD are candidates.
 * Open read-only, never acquire exclusive input or change permission policy. */
#include "internal.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static const struct {
    unsigned code;
    uint32_t bit;
} buttons[] = {
    {BTN_SOUTH, PORTICO_GAMEPAD_SOUTH},       {BTN_EAST, PORTICO_GAMEPAD_EAST},
    {BTN_WEST, PORTICO_GAMEPAD_WEST},         {BTN_NORTH, PORTICO_GAMEPAD_NORTH},
    {BTN_TL, PORTICO_GAMEPAD_LEFT_SHOULDER},  {BTN_TR, PORTICO_GAMEPAD_RIGHT_SHOULDER},
    {BTN_THUMBL, PORTICO_GAMEPAD_LEFT_STICK}, {BTN_THUMBR, PORTICO_GAMEPAD_RIGHT_STICK},
    {BTN_SELECT, PORTICO_GAMEPAD_SELECT},     {BTN_START, PORTICO_GAMEPAD_START},
    {BTN_DPAD_UP, PORTICO_GAMEPAD_UP},        {BTN_DPAD_DOWN, PORTICO_GAMEPAD_DOWN},
    {BTN_DPAD_LEFT, PORTICO_GAMEPAD_LEFT},    {BTN_DPAD_RIGHT, PORTICO_GAMEPAD_RIGHT},
    {BTN_MODE, PORTICO_GAMEPAD_GUIDE},
};

static void axis(pad_slot *slot, unsigned code, int value) {
    portico_gamepad_state *state = &slot->pending;
    if (code == ABS_HAT0X || code == ABS_HAT0Y) {
        slot->hat = pad_hat_axis(slot->hat, code == ABS_HAT0X, (float)value);
        return;
    }
    if (code > ABS_RZ)
        return;
    const struct input_absinfo *range = &slot->ranges[code];
    if (range->maximum <= range->minimum)
        return;
    /* Do not overflow even with the full signed evdev axis range. */
    double min = range->minimum, max = range->maximum;
    double normalized = ((double)value - min) / (max - min);
    float unit = normalized < 0 ? 0 : normalized > 1 ? 1 : (float)normalized;
    float stick = unit * 2.0f - 1.0f;
    if (min < 0 && max > 0 && value == 0)
        stick = 0;
    switch (code) {
    case ABS_X:
        state->left_x = stick;
        break;
    case ABS_Y:
        state->left_y = -stick;
        break;
    case ABS_RX:
        state->right_x = stick;
        break;
    case ABS_RY:
        state->right_y = -stick;
        break;
    case ABS_Z:
        state->left_trigger = unit;
        break;
    case ABS_RZ:
        state->right_trigger = unit;
        break;
    }
}

static void key(pad_slot *slot, unsigned code, bool down) {
    if (code == BTN_TL2 || code == BTN_TR2) {
        bool left = code == BTN_TL2;
        const struct input_absinfo *range = &slot->ranges[left ? ABS_Z : ABS_RZ];
        if (range->minimum == range->maximum)
            *(left ? &slot->pending.left_trigger : &slot->pending.right_trigger) = down ? 1 : 0;
        return;
    }
    for (size_t i = 0; i < sizeof buttons / sizeof buttons[0]; ++i)
        if (buttons[i].code == code) {
            const uint32_t held = slot->pending.held, bit = buttons[i].bit;
            pad_buttons(&slot->pending, down ? held | bit : held & ~bit);
            return;
        }
}

/* A bounded read can end in the middle of a report. Merge key and hat
 * representations at SYN_REPORT so a source change cannot produce a tap.
 * Other buttons can still report both edges within one report. */
static void publish(pad_slot *slot) {
    const uint32_t merged = slot->reported_hat | slot->hat;
    portico_gamepad_state next = slot->pending;
    next.id = slot->state.id;
    next.pressed = slot->state.pressed | (next.pressed & ~merged);
    next.released = slot->state.released | (next.released & ~merged);
    next.held = slot->state.held;
    pad_buttons(&next, slot->pending.held | slot->hat);
    slot->state = next;
    slot->reported_hat = slot->hat;
    slot->pending.pressed = slot->pending.released = 0;
}

/* evdev bitmaps are native unsigned-long arrays. */
#define WORD_BITS (sizeof(unsigned long) * CHAR_BIT)
typedef unsigned long key_map[(KEY_CNT + WORD_BITS - 1) / WORD_BITS];
static bool is_down(const key_map map, unsigned code) {
    return (map[code / WORD_BITS] & (1ul << (code % WORD_BITS))) != 0;
}

static bool sync_state(pad_slot *slot) {
    key_map held = {};
    if (ioctl(slot->fd, EVIOCGKEY(sizeof held), held) < 0)
        return false;
    slot->pending = (portico_gamepad_state){};
    slot->hat = 0;
    for (unsigned i = 0; i <= ABS_RZ; ++i)
        if (ioctl(slot->fd, EVIOCGABS(i), &slot->ranges[i]) >= 0)
            axis(slot, i, slot->ranges[i].value);
    for (size_t i = 0; i < sizeof buttons / sizeof buttons[0]; ++i)
        key(slot, buttons[i].code, is_down(held, buttons[i].code));
    key(slot, BTN_TL2, is_down(held, BTN_TL2));
    key(slot, BTN_TR2, is_down(held, BTN_TR2));
    for (unsigned i = ABS_HAT0X; i <= ABS_HAT0Y; ++i) {
        struct input_absinfo hat = {};
        if (ioctl(slot->fd, EVIOCGABS(i), &hat) >= 0 && hat.maximum > hat.minimum)
            axis(slot, i, hat.value);
    }
    /* An absolute snapshot recovers levels, not the lost intermediate edges. */
    slot->pending.pressed = slot->pending.released = 0;
    publish(slot);
    return true;
}

static void scan(portico_gamepad_manager *manager) {
    DIR *dir = opendir("/dev/input");
    if (!dir)
        return;
    for (struct dirent *entry; (entry = readdir(dir));) {
        const char *name = entry->d_name;
        if (strncmp(name, "event", 5) || name[5] < '0' || name[5] > '9')
            continue;
        char *end = nullptr;
        errno = 0;
        long index = strtol(name + 5, &end, 10);
        if (errno || *end || index > INT_MAX || pad_find(manager, (int)index))
            continue;
        int fd = openat(dirfd(dir), name, O_RDWR | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        bool writable = fd >= 0;
        if (fd < 0)
            fd = openat(dirfd(dir), name, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0)
            continue;
        key_map caps = {};
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof caps), caps) >= 0 && is_down(caps, BTN_GAMEPAD)) {
            pad_slot *slot = pad_connect(manager, (int)index);
            if (slot) {
                slot->fd = fd;
                slot->ff_id = -1;
                struct input_id dev_id = {};
                if (ioctl(fd, EVIOCGID, &dev_id) >= 0) {
                    slot->info.vendor_id = dev_id.vendor;
                    slot->info.product_id = dev_id.product;
                    slot->info.kind = pad_classify_vendor(dev_id.vendor);
                }
                if (ioctl(fd, EVIOCGNAME(sizeof slot->info.name), slot->info.name) < 0)
                    slot->info.name[0] = '\0';
                slot->info.name[PORTICO_GAMEPAD_NAME_MAX - 1] = '\0';
                if (writable) {
                    unsigned long ff_bits[(FF_CNT + WORD_BITS - 1) / WORD_BITS] = {};
                    if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof ff_bits), ff_bits) >= 0 &&
                        (ff_bits[FF_RUMBLE / WORD_BITS] & (1ul << (FF_RUMBLE % WORD_BITS))) != 0) {
                        slot->info.has_rumble = true;
                    }
                }
                if (sync_state(slot))
                    continue;
                *slot = (pad_slot){};
            }
        }
        close(fd);
    }
    closedir(dir);
}

static bool drain(pad_slot *slot) {
    /* Bound work when a device floods the queue. Leave unread records for
     * the next poll. Reconcile a kernel queue overrun from authoritative state. */
    for (unsigned batch = 0; batch < 8; ++batch) {
        struct input_event events[64];
        ssize_t bytes = read(slot->fd, events, sizeof events);
        if (bytes < 0)
            return errno == EAGAIN || errno == EINTR;
        if (!bytes || (size_t)bytes % sizeof events[0])
            return false;
        for (size_t i = 0; i < (size_t)bytes / sizeof events[0]; ++i) {
            const struct input_event *event = &events[i];
            if (event->type == EV_SYN && event->code == SYN_DROPPED)
                slot->dropped = true;
            if (slot->dropped) {
                if (event->type == EV_SYN && event->code == SYN_REPORT) {
                    slot->dropped = false;
                    if (!sync_state(slot))
                        return false;
                }
                continue;
            }
            if (event->type == EV_KEY)
                key(slot, event->code, event->value != 0);
            else if (event->type == EV_ABS)
                axis(slot, event->code, event->value);
            else if (event->type == EV_SYN && event->code == SYN_REPORT)
                publish(slot);
        }
    }
    return true;
}

static bool topology_changed(portico_gamepad_manager *manager) {
    if (manager->watch_fd >= 0) {
        char events[4096];
        ssize_t n = read(manager->watch_fd, events, sizeof events);
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            return false;
        /* Refresh even when /dev/input was removed and recreated. */
        close(manager->watch_fd);
        manager->watch_fd = -1;
    }
    struct timespec now = {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    uint64_t ms = (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
    if (ms < manager->next_scan_ms)
        return false;
    int fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    if (fd >= 0) {
        if (inotify_add_watch(fd, "/dev/input",
                              IN_CREATE | IN_DELETE | IN_ATTRIB | IN_MOVED_TO | IN_MOVED_FROM |
                                  IN_DELETE_SELF | IN_MOVE_SELF) >= 0)
            manager->watch_fd = fd;
        else
            close(fd);
    }
    /* Fallback for systems without inotify or with no /dev/input yet. */
    manager->next_scan_ms = manager->watch_fd < 0 ? ms + 1000 : 0;
    return true;
}

void pad_backend_poll(portico_gamepad_manager *manager) {
    bool rescan = topology_changed(manager);
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i) {
        pad_slot *slot = &manager->slots[i];
        if (slot->state.id && !drain(slot)) {
            close(slot->fd);
            *slot = (pad_slot){};
            rescan |= manager->next_scan_ms == 0;
        }
    }
    if (rescan)
        scan(manager);
}

bool pad_backend_rumble(pad_slot *slot, float low, float high, uint32_t duration_ms) {
    if (!slot || slot->fd < 0 || !slot->info.has_rumble)
        return false;
    if (duration_ms == 0 || (low <= 0.0f && high <= 0.0f)) {
        if (slot->ff_id >= 0) {
            struct input_event stop = {.type = EV_FF, .code = (uint16_t)slot->ff_id, .value = 0};
            (void)write(slot->fd, &stop, sizeof stop);
        }
        return true;
    }
    struct ff_effect effect = {
        .type = FF_RUMBLE,
        .id = (int16_t)slot->ff_id,
        .replay =
            {
                .length = (uint16_t)(duration_ms > UINT16_MAX ? UINT16_MAX : duration_ms),
                .delay = 0,
            },
        .u.rumble =
            {
                .strong_magnitude = (uint16_t)(low * 65535.0f + 0.5f),
                .weak_magnitude = (uint16_t)(high * 65535.0f + 0.5f),
            },
    };
    if (ioctl(slot->fd, EVIOCSFF, &effect) < 0)
        return false;
    slot->ff_id = effect.id;
    struct input_event play = {.type = EV_FF, .code = (uint16_t)effect.id, .value = 1};
    return write(slot->fd, &play, sizeof play) == (ssize_t)sizeof play;
}

void pad_backend_close(portico_gamepad_manager *manager) {
    if (manager->watch_fd >= 0)
        close(manager->watch_fd);
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i)
        if (manager->slots[i].state.id) {
            if (manager->slots[i].ff_id >= 0)
                (void)ioctl(manager->slots[i].fd, EVIOCRMFF, manager->slots[i].ff_id);
            close(manager->slots[i].fd);
        }
}
