#include "internal.h"
#include <stdio.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>

static float stick(SHORT sample) {
    return sample < 0 ? (float)sample / 32768.0f : (float)sample / 32767.0f;
}

void pad_backend_poll(portico_gamepad_manager *manager) {
    /* Probing an empty XInput slot can be expensive on Windows. */
    const uint64_t now = GetTickCount64();
    bool discover = now >= manager->next_scan_ms;
    if (discover)
        manager->next_scan_ms = now + 500;
    for (int i = 0; i < XUSER_MAX_COUNT; ++i) {
        pad_slot *slot = pad_find(manager, i);
        if (!slot && !discover)
            continue;
        XINPUT_STATE sample = {};
        const DWORD result = XInputGetState((DWORD)i, &sample);
        if (result != ERROR_SUCCESS) {
            /* A failed sample alone does not end a connection. Retain the last
             * snapshot and retry known slots on the next poll. */
            if (slot && result == ERROR_DEVICE_NOT_CONNECTED)
                *slot = (pad_slot){};
            continue;
        }
        if (!slot) {
            slot = pad_connect(manager, i);
            if (slot) {
                slot->info.vendor_id = 0x045eu;
                slot->info.kind = PORTICO_GAMEPAD_KIND_XBOX;
                slot->info.has_rumble = true;
                snprintf(slot->info.name, sizeof slot->info.name, "XInput Controller %d", i + 1);
            }
        }
        if (!slot)
            continue;
        portico_gamepad_state *state = &slot->state;
        const XINPUT_GAMEPAD *pad = &sample.Gamepad;
        static const struct {
            WORD native;
            uint32_t bit;
        } buttons[] = {
            {XINPUT_GAMEPAD_A, PORTICO_GAMEPAD_SOUTH},
            {XINPUT_GAMEPAD_B, PORTICO_GAMEPAD_EAST},
            {XINPUT_GAMEPAD_X, PORTICO_GAMEPAD_WEST},
            {XINPUT_GAMEPAD_Y, PORTICO_GAMEPAD_NORTH},
            {XINPUT_GAMEPAD_LEFT_SHOULDER, PORTICO_GAMEPAD_LEFT_SHOULDER},
            {XINPUT_GAMEPAD_RIGHT_SHOULDER, PORTICO_GAMEPAD_RIGHT_SHOULDER},
            {XINPUT_GAMEPAD_LEFT_THUMB, PORTICO_GAMEPAD_LEFT_STICK},
            {XINPUT_GAMEPAD_RIGHT_THUMB, PORTICO_GAMEPAD_RIGHT_STICK},
            {XINPUT_GAMEPAD_BACK, PORTICO_GAMEPAD_SELECT},
            {XINPUT_GAMEPAD_START, PORTICO_GAMEPAD_START},
            {XINPUT_GAMEPAD_DPAD_UP, PORTICO_GAMEPAD_UP},
            {XINPUT_GAMEPAD_DPAD_DOWN, PORTICO_GAMEPAD_DOWN},
            {XINPUT_GAMEPAD_DPAD_LEFT, PORTICO_GAMEPAD_LEFT},
            {XINPUT_GAMEPAD_DPAD_RIGHT, PORTICO_GAMEPAD_RIGHT},
        };
        uint32_t held = 0;
        for (size_t j = 0; j < sizeof buttons / sizeof buttons[0]; ++j)
            if (pad->wButtons & buttons[j].native)
                held |= buttons[j].bit;
        pad_buttons(state, held);
        state->left_x = stick(pad->sThumbLX);
        state->left_y = stick(pad->sThumbLY);
        state->right_x = stick(pad->sThumbRX);
        state->right_y = stick(pad->sThumbRY);
        state->left_trigger = (float)pad->bLeftTrigger / 255.0f;
        state->right_trigger = (float)pad->bRightTrigger / 255.0f;
    }
}

bool pad_backend_rumble(pad_slot *slot, float low, float high, uint32_t duration_ms) {
    if (!slot || slot->key < 0 || slot->key >= XUSER_MAX_COUNT)
        return false;
    XINPUT_VIBRATION vib = {};
    if (duration_ms > 0) {
        vib.wLeftMotorSpeed = (WORD)(low * 65535.0f + 0.5f);
        vib.wRightMotorSpeed = (WORD)(high * 65535.0f + 0.5f);
    }
    return XInputSetState((DWORD)slot->key, &vib) == ERROR_SUCCESS;
}

void pad_backend_close(portico_gamepad_manager *manager) {
    for (size_t i = 0; i < PORTICO_GAMEPAD_CAPACITY; ++i) {
        if (manager->slots[i].state.id)
            (void)pad_backend_rumble(&manager->slots[i], 0.0f, 0.0f, 0);
    }
}
