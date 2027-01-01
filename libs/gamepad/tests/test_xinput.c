/* Link the production XInput poller against a deterministic four-slot feed. */
#define WIN32_LEAN_AND_MEAN
#include "../src/internal.h"
#include "optics_test.h"
#include <windows.h>
#include <xinput.h>

static DWORD status[XUSER_MAX_COUNT];
static XINPUT_STATE samples[XUSER_MAX_COUNT];
static XINPUT_VIBRATION motors[XUSER_MAX_COUNT];

DWORD WINAPI XInputGetState(DWORD index, XINPUT_STATE *sample) {
    OT_REQUIRE(index < XUSER_MAX_COUNT);
    if (status[index] != ERROR_SUCCESS)
        return status[index];
    *sample = samples[index];
    return ERROR_SUCCESS;
}

DWORD WINAPI XInputSetState(DWORD index, XINPUT_VIBRATION *vibration) {
    OT_REQUIRE(index < XUSER_MAX_COUNT && vibration);
    if (status[index] != ERROR_SUCCESS)
        return status[index];
    motors[index] = *vibration;
    return ERROR_SUCCESS;
}

int main(void) {
    portico_gamepad_manager *manager = portico_gamepad_open(nullptr);
    OT_REQUIRE(manager);
    status[1] = ERROR_DEVICE_NOT_CONNECTED;
    status[2] = ERROR_BUSY;
    samples[0].Gamepad = (XINPUT_GAMEPAD){.wButtons = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_UP,
                                          .sThumbLX = -32768,
                                          .sThumbRY = 32767,
                                          .bLeftTrigger = 255};
    samples[3].Gamepad.wButtons = XINPUT_GAMEPAD_B;
    portico_gamepad_view view = portico_gamepad_poll(manager);
    OT_REQUIRE(view.count == 2);
    const portico_gamepad_state first = view.states[0];
    const uint32_t other = view.states[1].id;
    OT_EXPECT(first.pressed == (PORTICO_GAMEPAD_SOUTH | PORTICO_GAMEPAD_UP));
    OT_EXPECT(first.held == first.pressed && !first.released);
    OT_EXPECT(first.left_x == -1 && first.right_y == 1 && first.left_trigger == 1);
    OT_EXPECT(view.states[1].pressed == PORTICO_GAMEPAD_EAST && first.id != other);
    /* A temporary read error cannot retire a live slot, replay its edges,
     * or delay recovery until the next discovery pass. */
    manager->next_scan_ms = UINT64_MAX;
    status[0] = ERROR_BUSY;
    samples[0].Gamepad.wButtons = XINPUT_GAMEPAD_A;
    samples[3].Gamepad.wButtons = XINPUT_GAMEPAD_X;
    view = portico_gamepad_poll(manager);
    OT_REQUIRE(view.count == 2);
    OT_EXPECT(view.states[0].id == first.id && view.states[0].held == first.held);
    OT_EXPECT(!view.states[0].pressed && !view.states[0].released);
    OT_EXPECT(view.states[0].left_x == first.left_x && view.states[0].right_y == first.right_y);
    OT_EXPECT(view.states[1].id == other && view.states[1].pressed == PORTICO_GAMEPAD_WEST &&
              view.states[1].released == PORTICO_GAMEPAD_EAST);
    status[0] = ERROR_SUCCESS;
    view = portico_gamepad_poll(manager);
    OT_REQUIRE(view.count == 2);
    OT_EXPECT(view.states[0].id == first.id);
    OT_EXPECT(!view.states[0].pressed && view.states[0].released == PORTICO_GAMEPAD_UP);
    status[0] = ERROR_DEVICE_NOT_CONNECTED;
    view = portico_gamepad_poll(manager);
    OT_REQUIRE(view.count == 1);
    OT_EXPECT(view.states[0].id == other && !view.states[0].pressed);
    status[0] = ERROR_SUCCESS;
    samples[0] = (XINPUT_STATE){};
    view = portico_gamepad_poll(manager);
    OT_REQUIRE(view.count == 1);
    OT_EXPECT(view.states[0].id == other);
    manager->next_scan_ms = 0;
    view = portico_gamepad_poll(manager);
    OT_REQUIRE(view.count == 2);
    OT_EXPECT(view.states[0].id != first.id && !view.states[0].held && !view.states[0].released);
    OT_EXPECT(view.states[1].id == other);

    /* The second live pad occupies XInput slot 3, not its snapshot index. */
    const portico_gamepad_rumble_opts rumble = {
        .id = other, .low_frequency = 0.5f, .high_frequency = 1.0f, .duration_ms = 1000};
    OT_EXPECT(portico_gamepad_rumble(manager, &rumble));
    OT_EXPECT(motors[3].wLeftMotorSpeed == 32768 && motors[3].wRightMotorSpeed == 65535);
    OT_EXPECT(!motors[0].wLeftMotorSpeed && !motors[0].wRightMotorSpeed);
    portico_gamepad_close(manager);
    OT_EXPECT(!motors[3].wLeftMotorSpeed && !motors[3].wRightMotorSpeed);
    return OT_REPORT();
}
