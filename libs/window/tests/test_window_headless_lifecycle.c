#include "optics_test.h"

#include <portico/window/headless.h>

int main(void) {
    portico_window_headless *win = nullptr;
    OT_REQUIRE(portico_window_headless_create(
                   &(portico_window_headless_desc){.width = 160, .height = 120, .scale = 1.0f},
                   &win) == OPTICS_GFX_OK);
    OT_REQUIRE(win != nullptr);
    OT_REQUIRE(portico_window_headless_step(win, 1.0f / 60.0f) == OPTICS_GFX_OK);
    uint32_t pw = 0, ph = 0;
    OT_EXPECT(portico_window_headless_pixel_size(win, &pw, &ph));
    OT_EXPECT(pw == 160u && ph == 120u);
    portico_window_headless_destroy(win);
    return OT_REPORT();
}
