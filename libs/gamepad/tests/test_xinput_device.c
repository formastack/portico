#define WIN32_LEAN_AND_MEAN
#include "optics_test.h"
#include <portico/gamepad.h>
#include <windows.h>
#include <xinput.h>

int main(void) {
    portico_gamepad_manager *manager = portico_gamepad_open(nullptr);
    OT_REQUIRE(manager);
    size_t connected = 0;
    for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        XINPUT_STATE state = {};
        if (XInputGetState(i, &state) == ERROR_SUCCESS)
            ++connected;
    }
    const portico_gamepad_view view = portico_gamepad_poll(manager);
    OT_EXPECT(view.count == connected);
    for (size_t i = 0; i < view.count; ++i) {
        const portico_gamepad_state *s = &view.states[i];
        OT_EXPECT(s->id && s->held == s->pressed && !s->released);
        OT_EXPECT(s->left_x >= -1 && s->left_x <= 1 && s->left_y >= -1 && s->left_y <= 1);
        OT_EXPECT(s->right_x >= -1 && s->right_x <= 1 && s->right_y >= -1 && s->right_y <= 1);
        OT_EXPECT(s->left_trigger >= 0 && s->left_trigger <= 1);
        OT_EXPECT(s->right_trigger >= 0 && s->right_trigger <= 1);
    }
    portico_gamepad_close(manager);
    OT_SKIP_IF(!connected, "XInput discovery checked, no controller connected");
    return OT_REPORT();
}
