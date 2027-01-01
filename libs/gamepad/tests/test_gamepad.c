/* Link a deterministic provider to the production ID allocator and poll path. */
#include "../src/android_devices.h"
#include <stdio.h>

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr);                             \
            return 1;                                                                              \
        }                                                                                          \
    } while (false)

static bool closed;
static uint32_t rumble_calls;
static float last_low, last_high;
static uint32_t last_duration;

void pad_backend_poll(portico_gamepad_manager *manager) {
    (void)manager;
}

void pad_backend_close(portico_gamepad_manager *manager) {
    (void)manager;
    closed = true;
}

bool pad_backend_rumble(pad_slot *slot, float low, float high, uint32_t duration_ms) {
    (void)slot;
    ++rumble_calls;
    last_low = low;
    last_high = high;
    last_duration = duration_ms;
    return true;
}

int main(void) {
#ifdef __ANDROID__
    CHECK(!portico_gamepad_open(nullptr));
    /* The deterministic provider never invokes JNI. */
    const portico_gamepad_opts opts = {.android_vm = &closed};
    portico_gamepad_manager *m = portico_gamepad_open(&opts);
#else
    portico_gamepad_manager *m = portico_gamepad_open(nullptr);
#endif
    CHECK(m);
    CHECK(!portico_gamepad_poll(m).count);
    pad_slot *first = pad_connect(m, 0);
    CHECK(first && pad_connect(m, 0) == first);
    uint32_t id = first->state.id;
    CHECK(id);
    pad_set(first, PORTICO_GAMEPAD_START, true);
    pad_set(first, PORTICO_GAMEPAD_START, false);
    pad_set(first, PORTICO_GAMEPAD_EAST, true);
    portico_gamepad_view view = portico_gamepad_poll(m);
    CHECK(view.count == 1 && view.states[0].id == id);
    CHECK(view.states[0].held == PORTICO_GAMEPAD_EAST);
    CHECK(view.states[0].pressed == (PORTICO_GAMEPAD_START | PORTICO_GAMEPAD_EAST));
    CHECK(view.states[0].released == PORTICO_GAMEPAD_START);
    pad_set(first, PORTICO_GAMEPAD_EAST, true);
    CHECK(view.states[0].released == PORTICO_GAMEPAD_START);
    view = portico_gamepad_poll(m);
    CHECK(!view.states[0].pressed && !view.states[0].released);
    CHECK(view.states[0].held == PORTICO_GAMEPAD_EAST);

    /* A failed Android discovery discards the partial scan. */
    android_devices partial = {};
    android_devices_observe(&partial, m, 42);
    CHECK(!pad_find(m, 42) && m->last_id == id);
    CHECK(first->state.held == PORTICO_GAMEPAD_EAST);

    m->last_id = UINT32_MAX;
    pad_slot *other = pad_connect(m, 1);
    CHECK(other && other->state.id && other->state.id != id);
    uint32_t other_id = other->state.id;
    *first = (pad_slot){};
    view = portico_gamepad_poll(m);
    CHECK(view.count == 1 && view.states[0].id == other_id);
    first = pad_connect(m, 0);
    CHECK(first && first->state.id != id && !first->state.held);
    for (int i = 2; i < PORTICO_GAMEPAD_CAPACITY; ++i)
        CHECK(pad_connect(m, i));
    CHECK(!pad_connect(m, PORTICO_GAMEPAD_CAPACITY));
    CHECK(portico_gamepad_poll(m).count == PORTICO_GAMEPAD_CAPACITY);

    /* Device zero unplugged while full. Keep the surviving held button
     * and accept the newly connected controller during this poll. */
    pad_set(other, PORTICO_GAMEPAD_EAST, true);
    android_devices complete = {};
    android_devices_observe(&complete, m, 42);
    for (int i = 1; i < PORTICO_GAMEPAD_CAPACITY; ++i)
        android_devices_observe(&complete, m, i);
    android_devices_apply(&complete, m);
    CHECK(!pad_find(m, 0) && pad_find(m, 42));
    CHECK(pad_find(m, 1) == other && other->state.id == other_id);
    CHECK(other->state.held == PORTICO_GAMEPAD_EAST);
    CHECK(portico_gamepad_poll(m).count == PORTICO_GAMEPAD_CAPACITY);
    /* Input cancellation must neutralize all devices without manufacturing
     * a hotplug, pending press or second release after the next poll. */
    pad_slot *added = pad_find(m, 42);
    uint32_t added_id = added->state.id;
    pad_set(added, PORTICO_GAMEPAD_START, true);
    pad_hat(other, true, -1);
    added->state.right_y = 1;
    other->state.left_trigger = 1;
#ifdef __ANDROID__
    other->digital_left = other->analog_left = true;
#endif
    android_devices_cancel(m);
    android_devices_cancel(m);
    CHECK(pad_find(m, 42) == added && added->state.id == added_id);
    CHECK(pad_find(m, 1) == other && other->state.id == other_id);
    CHECK(!added->state.right_y && !other->state.left_trigger);
    CHECK(!added->keys && !other->hat && !other->keys);
#ifdef __ANDROID__
    CHECK(!other->digital_left && !other->analog_left);
#endif
    view = portico_gamepad_poll(m);
    CHECK(view.count == PORTICO_GAMEPAD_CAPACITY);
    for (size_t i = 0; i < view.count; ++i) {
        const portico_gamepad_state s = view.states[i];
        CHECK(!s.held && !s.pressed);
        CHECK(s.released == (s.id == added_id   ? PORTICO_GAMEPAD_START
                             : s.id == other_id ? PORTICO_GAMEPAD_EAST | PORTICO_GAMEPAD_LEFT
                                                : 0));
    }
    CHECK(!added->state.released && !other->state.released);
    pad_set(added, PORTICO_GAMEPAD_START, true);
    CHECK(added->state.pressed == PORTICO_GAMEPAD_START);
    added->info.vendor_id = 0x054cu;
    added->info.product_id = 0x0ce6u;
    added->info.kind = pad_classify_vendor(added->info.vendor_id);
    added->info.has_rumble = true;
    portico_gamepad_info info = {};
    CHECK(portico_gamepad_get_info(m, added_id, &info));
    CHECK(info.id == added_id && info.kind == PORTICO_GAMEPAD_KIND_PLAYSTATION && info.has_rumble);
    CHECK(!portico_gamepad_get_info(m, 999999u, &info));
    CHECK(portico_gamepad_rumble(m, &(portico_gamepad_rumble_opts){.id = added_id,
                                                                   .low_frequency = 0.5f,
                                                                   .high_frequency = 0.25f,
                                                                   .duration_ms = 120}));
    CHECK(rumble_calls == 1 && last_low == 0.5f && last_high == 0.25f && last_duration == 120);
    CHECK(!portico_gamepad_rumble(
        m, &(portico_gamepad_rumble_opts){
               .id = added_id, .low_frequency = 1.5f, .high_frequency = 0.0f, .duration_ms = 50}));
    CHECK(!portico_gamepad_rumble(
        m, &(portico_gamepad_rumble_opts){
               .id = other_id, .low_frequency = 0.5f, .high_frequency = 0.5f, .duration_ms = 50}));
    portico_gamepad_close(m);
    CHECK(closed);
    portico_gamepad_close(nullptr);
    return 0;
}
