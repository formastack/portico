#include "../../version.h"
#include "internal.h"
#include <stdlib.h>

PORTICO_DEFINE_VERSION(portico_gamepad, PORTICO_GAMEPAD)

static bool id_in_use(const portico_gamepad_manager *manager, uint32_t id) {
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i)
        if (manager->slots[i].state.id == id)
            return true;
    return false;
}

pad_slot *pad_connect(portico_gamepad_manager *manager, int key) {
    pad_slot *existing = pad_find(manager, key);
    if (existing)
        return existing;
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i) {
        pad_slot *slot = &manager->slots[i];
        if (slot->state.id)
            continue;
        do {
            ++manager->last_id;
        } while (!manager->last_id || id_in_use(manager, manager->last_id));
        *slot = (pad_slot){.key = key, .state.id = manager->last_id, .info.id = manager->last_id};
#if defined(__linux__) && !defined(__ANDROID__)
        slot->ff_id = -1;
#endif
        return slot;
    }
    return nullptr;
}

portico_gamepad_manager *portico_gamepad_open(const portico_gamepad_opts *opts) {
#ifdef __ANDROID__
    if (!opts || !opts->android_vm)
        return nullptr;
#else
    (void)opts;
#endif
    portico_gamepad_manager *manager = calloc(1, sizeof *manager);
    if (!manager)
        return nullptr;
#ifdef __ANDROID__
    manager->vm = opts->android_vm;
#elif defined(__linux__)
    manager->watch_fd = -1;
#endif
    return manager;
}

portico_gamepad_view portico_gamepad_poll(portico_gamepad_manager *manager) {
    if (!manager)
        return (portico_gamepad_view){};
    pad_backend_poll(manager);
    size_t count = 0;
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i) {
        portico_gamepad_state *state = &manager->slots[i].state;
        if (!state->id)
            continue;
        manager->snapshot[count++] = *state;
        state->pressed = state->released = 0;
    }
    return (portico_gamepad_view){manager->snapshot, count};
}

bool portico_gamepad_get_info(const portico_gamepad_manager *manager, uint32_t id,
                              portico_gamepad_info *out) {
    if (!manager || !id || !out)
        return false;
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i) {
        const pad_slot *slot = &manager->slots[i];
        if (slot->state.id == id) {
            *out = slot->info;
            out->id = id;
            return true;
        }
    }
    return false;
}

bool portico_gamepad_rumble(portico_gamepad_manager *manager,
                            const portico_gamepad_rumble_opts *opts) {
    if (!manager || !opts || !opts->id)
        return false;
    const float lo = opts->low_frequency;
    const float hi = opts->high_frequency;
    if (!(lo >= 0.0f && lo <= 1.0f) || !(hi >= 0.0f && hi <= 1.0f))
        return false;
    pad_slot *slot = pad_find_id(manager, opts->id);
    if (!slot || !slot->info.has_rumble)
        return false;
    return pad_backend_rumble(slot, lo, hi, opts->duration_ms);
}

void portico_gamepad_close(portico_gamepad_manager *manager) {
    if (manager) {
        pad_backend_close(manager);
        free(manager);
    }
}
