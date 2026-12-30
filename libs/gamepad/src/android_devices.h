#ifndef PORTICO_GAMEPAD_ANDROID_DEVICES_H
#define PORTICO_GAMEPAD_ANDROID_DEVICES_H

#include "internal.h"

/* An input queue can disappear before sending the final release.
 * Connection identity belongs to discovery and survives cancellation. */
static inline void android_device_cancel(pad_slot *slot) {
    portico_gamepad_state *s = &slot->state;
    *slot = (pad_slot){.key = slot->key, .state = {.id = s->id, .released = s->released | s->held}};
}

static inline void android_devices_cancel(portico_gamepad_manager *manager) {
    if (manager)
        for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i)
            if (manager->slots[i].state.id)
                android_device_cancel(&manager->slots[i]);
}

/* A failed InputDevice query must leave every live connection intact.
 * Stage new IDs separately so a full manager can replace a disconnected
 * controller in the same scan, regardless of Android enumeration order. */
typedef struct android_devices {
    bool present[PORTICO_GAMEPAD_CAPACITY];
    int additions[PORTICO_GAMEPAD_CAPACITY];
    size_t count;
} android_devices;

static inline void android_devices_observe(android_devices *scan, portico_gamepad_manager *manager,
                                           int id) {
    pad_slot *slot = pad_find(manager, id);
    if (slot)
        scan->present[slot - manager->slots] = true;
    else if (scan->count < PORTICO_GAMEPAD_CAPACITY)
        scan->additions[scan->count++] = id;
}

static inline void android_devices_apply(const android_devices *scan,
                                         portico_gamepad_manager *manager) {
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i)
        if (!scan->present[i])
            manager->slots[i] = (pad_slot){};
    for (size_t i = 0; i < scan->count; ++i)
        if (!pad_connect(manager, scan->additions[i]))
            break;
}

#endif
