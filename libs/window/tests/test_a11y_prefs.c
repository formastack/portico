/* Portable startup and registration contract. test_portal_settings covers
 * live Linux delivery with a private D-Bus peer. */
#include "optics_test.h"
#include <portico/window/a11y_prefs.h>

static void on_prefs(const portico_window_a11y_prefs *prefs, void *user) {
    (void)prefs;
    *(bool *)user = true;
}

int main(void) {
    portico_window_a11y_prefs prefs = portico_window_a11y_prefs_query();
    OT_EXPECT(prefs.text_scale > 0.0f && prefs.text_scale <= 10.0f);
    OT_EXPECT(portico_window_a11y_prefs_watch(nullptr, nullptr) == -1);

    bool fired = false;
    int status = portico_window_a11y_prefs_watch(on_prefs, &fired);
    OT_EXPECT(status == 0 || status == -1);
    portico_window_a11y_prefs_unwatch();
    portico_window_a11y_prefs_unwatch();
    OT_EXPECT(!fired);
    return OT_REPORT();
}
