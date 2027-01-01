#ifndef PORTICO_GAMEPAD_INTERNAL_H
#define PORTICO_GAMEPAD_INTERNAL_H
#include <portico/gamepad.h>

#if defined(__linux__) && !defined(__ANDROID__)
#include <linux/input.h>
#endif

typedef struct pad_slot {
    portico_gamepad_state state;
    portico_gamepad_info info;
    int key;
    /* Android and evdev can report one D-pad as both keys and hat axes. */
    uint32_t keys, hat;
#if defined(__ANDROID__)
    bool analog_left, analog_right;
    bool digital_left, digital_right;
#elif defined(__linux__)
    int fd;
    int ff_id;
    bool dropped;
    /* Raw key and axis changes since the last SYN_REPORT. */
    portico_gamepad_state pending;
    uint32_t reported_hat;
    /* ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ. */
    struct input_absinfo ranges[6];
#endif
} pad_slot;

struct portico_gamepad_manager {
    uint32_t last_id;
    pad_slot slots[PORTICO_GAMEPAD_CAPACITY];
    portico_gamepad_state snapshot[PORTICO_GAMEPAD_CAPACITY];
    uint64_t next_scan_ms;
#if defined(__ANDROID__)
    void *vm;
#elif defined(__linux__)
    int watch_fd;
#endif
};

static inline pad_slot *pad_find(portico_gamepad_manager *manager, int key) {
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i) {
        pad_slot *slot = &manager->slots[i];
        if (slot->state.id && slot->key == key)
            return slot;
    }
    return nullptr;
}

static inline pad_slot *pad_find_id(portico_gamepad_manager *manager, uint32_t id) {
    if (!manager || !id)
        return nullptr;
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i) {
        pad_slot *slot = &manager->slots[i];
        if (slot->state.id == id)
            return slot;
    }
    return nullptr;
}

static inline portico_gamepad_kind pad_classify_vendor(uint16_t vendor_id) {
    switch (vendor_id) {
    case 0x054cu: /* Sony Interactive Entertainment */
        return PORTICO_GAMEPAD_KIND_PLAYSTATION;
    case 0x057eu: /* Nintendo */
        return PORTICO_GAMEPAD_KIND_NINTENDO;
    case 0x045eu: /* Microsoft */
    case 0x28deu: /* Valve */
        return PORTICO_GAMEPAD_KIND_XBOX;
    default:
        return PORTICO_GAMEPAD_KIND_GENERIC;
    }
}

pad_slot *pad_connect(portico_gamepad_manager *manager, int key);
void pad_backend_poll(portico_gamepad_manager *manager);
void pad_backend_close(portico_gamepad_manager *manager);
bool pad_backend_rumble(pad_slot *slot, float low, float high, uint32_t duration_ms);

static inline void pad_buttons(portico_gamepad_state *state, uint32_t held) {
    state->pressed |= held & ~state->held;
    state->released |= state->held & ~held;
    state->held = held;
}

static inline void pad_set(pad_slot *slot, uint32_t mask, bool down) {
    slot->keys = down ? slot->keys | mask : slot->keys & ~mask;
    pad_buttons(&slot->state, slot->keys | slot->hat);
}

static inline uint32_t pad_hat_axis(uint32_t hat, bool horizontal, float value) {
    uint32_t negative = horizontal ? PORTICO_GAMEPAD_LEFT : PORTICO_GAMEPAD_UP;
    uint32_t positive = horizontal ? PORTICO_GAMEPAD_RIGHT : PORTICO_GAMEPAD_DOWN;
    hat &= ~(negative | positive);
    if (value < -0.5f)
        hat |= negative;
    else if (value > 0.5f)
        hat |= positive;
    return hat;
}

static inline void pad_hat(pad_slot *slot, bool horizontal, float value) {
    slot->hat = pad_hat_axis(slot->hat, horizontal, value);
    pad_buttons(&slot->state, slot->keys | slot->hat);
}
#endif
