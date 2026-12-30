/*
 * Bindgen translation unit for the window bindings.
 *
 * Pulls the full public surface of libportico_window. window depends on gfx only; its
 * pkg-config `Requires: optics-gfx` propagates the gfx include path.
 */
#include <portico/window.h>
#ifdef __ANDROID__
#include <portico/window/android.h>
#endif
