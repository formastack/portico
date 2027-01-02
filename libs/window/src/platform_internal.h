/* platform_internal.h — portable platform interface for window.
 *
 * One backend is selected at configure time. The event thread owns the
 * native window and callbacks. A presentation worker may consume tickets.
 * Join the worker before detaching a borrowed surface. Keep the active
 * window published until shutdown callbacks complete.
 *
 *   void portico_window_request_animation_frame_<backend>(void);
 *     Implements the public portico_window_request_animation_frame(): set a flag so
 *     the loop keeps the active (~60 Hz) cadence for one more frame. No-op
 *     when no app is running.
 *
 * Public window/cursor APIs (window/window.h, window/cursor.h) are context-free
 * — portico_window_minimize(), portico_window_set_cursor(), etc. take no handle. Each
 * backend therefore keeps a single static "active platform" pointer (see
 * g_active_pl in wayland/run.c), published at the top of
 * portico_window_app_run_<backend>() and cleared before teardown, and implements
 * every function declared in window/window.h and window/cursor.h against it.
 * They are documented as thread-affine to portico_window_run and must be safe
 * no-ops when no app is active. portico_window_focus() may legitimately be a
 * permanent no-op on platforms where clients cannot raise themselves
 * (Wayland); implement the hook anyway.
 *
 * Wakeup seam (platform_wakeup.h):
 *   The backend registers a kick via portico_window_platform_wakeup_set_kick()
 *   before entering its loop, unregisters after, and calls
 *   portico_window_platform_wakeup_drain() whenever the kick fired. This is how
 *   cross-thread subsystems (the colour-scheme watcher, async clipboard
 *   reads) reach the main thread — and, through the public
 *   portico_window_post_to_main_thread() (window/app.h, implemented in app.c on top of
 *   the same seam), how hosts deliver work from arbitrary threads. See
 *   platform_wakeup.h for the per-platform recipe. Teardown order matters:
 *   unregister the kick BEFORE the final drain, so detached threads that
 *   post late fail cleanly instead of queueing jobs nothing would drain.
 *
 * Input mapping (platform_input.h):
 *   Native pointer button codes are translated to portico_window_pointer_button and
 *   then to PORTICO_WINDOW_BUTTON_* indices via portico_window_pointer_button_index(). Never
 *   include another platform's headers (linux/input-event-codes.h is
 *   Linux-only, windows.h Win32-only, …).
 *
 * Event seam (event_internal.h, ADR-0107):
 *   Every native event is reified into one portico_window_event and routed through
 *   portico_window__event_seam_emit() BEFORE it is applied to the backend
 *   accumulator; only survivors are folded into portico_window_input. A backend must
 *   not write portico_window_input directly, and must not apply an event the seam
 *   dropped. Host rewrites are read back out of the same portico_window_event. Emit
 *   order is arrival order; window stamps the monotonic sequence.
 *
 * Keyboard contract (all three backends MUST hold these; ui relies on
 * them):
 *   (a) Both edges are reported: every mappable key produces a
 *       portico_window_key_event with pressed=true on key-down and pressed=false on
 *       key-up. (Win32: WM_KEYDOWN/UP; Cocoa: keyDown:/keyUp:; Wayland:
 *       wl_keyboard.key state.)
 *   (b) The key id is the shared keymap's (platform_keymap.h, ADR-0202),
 *       never a backend's own: named keys by native code, every other key
 *       by its character with no modifiers in the active layout, letters
 *       lowercased ('a', never 'A'; '1', never '!'). Shift state travels in
 *       portico_window_input.mods only, so Ctrl/Shift chords compare equal
 *       across platforms. The unmodified character is Wayland's level-0
 *       keysym (xkb_keymap_key_get_syms_by_level), Win32's
 *       MapVirtualKeyW(MAPVK_VK_TO_CHAR), Cocoa's
 *       charactersByApplyingModifiers:0; none depends on modifier state, so
 *       press and release always carry the same key id. Keypad keys report
 *       the key they act as (Enter = RETURN, digits and operators their
 *       ASCII, Num Lock off the navigation sentinels).
 *       Scope: ALL printable ASCII (0x20–0x7E) produces a key event on
 *       every backend — letters, digits, punctuation and space alike —
 *       so host shortcuts can match characters directly (e.g. 'z', ',',
 *       ' '). The split is therefore: printable-ASCII key events carry
 *       the ASCII codepoint as the key id; NON-ASCII printable input
 *       (accented letters, CJK, other scripts) never produces a key event
 *       on any backend — it arrives as committed text only (IME or
 *       layout), which is the channel editors must consume for content.
 *       Shortcut matching should never rely on non-ASCII key events.
 *   (c) portico_window_key_event.repeat marks synthesised auto-repeat presses:
 *       Wayland implements client-side repeat from the compositor's
 *       wl_keyboard.repeat_info (a timerfd in the event loop re-emits the
 *       held key, with its text, until key-up / focus loss / modifier
 *       change), Win32 reads lParam bit 30, Cocoa reads isARepeat. ui
 *       treats a repeat exactly like a press (no widget filters on the
 *       flag), so a backend without repeat support may leave it false.
 *   (d) Committed text still carries the SHIFTED characters (the xkb UTF-8
 *       string / WM_CHAR / insertText:) — only the key id is normalised.
 *   (e) Control characters never travel as committed text: the backends
 *       agree via the shared portico_window_cp_is_text predicate (platform_text.h),
 *       which rejects the C0 range AND U+007F DEL. DEL is the trap: the
 *       Delete keysym's xkb UTF-8 mapping and Win32's WM_CHAR for
 *       Ctrl+Backspace are both exactly 0x7f, so a plain ">= 0x20" test
 *       leaks an invisible "\x7f" into text_utf8 alongside the key event.
 *       The intent rides the portico_window_key_event (PORTICO_WINDOW_KEY_DELETE); editors
 *       would otherwise insert garbage on every Delete press.
 *
 * IME truncation contract: every string funneled into portico_window_input's
 * fixed-size buffers (text_utf8[256] / preedit_utf8[PORTICO_WINDOW_PREEDIT_MAX=256])
 * is clipped with the shared boundary-aware helpers in platform_text.h —
 * never a raw byte cap, which can split a multi-byte sequence and hand
 * ui invalid UTF-8. Backend staging buffers (the Wayland accumulator's
 * text/preedit, the IME commit slot) are sized to match and pinned by
 * static_assert against the portico_window_input members.
 *
 * ui contract (unchanged, platform-neutral): fold native input into one
 * portico_window_input per frame; wire portico_window_ui_services
 * clipboard{set_text,request_text,user} to the native clipboard; drive
 * portico_window_a11y_update(ui) once per frame after the UI frame when the a11y bridge is running
 * (Linux: also integrate the bridge's fd via src/a11y/a11y_internal.h; Win32/Cocoa ship their own
 * bridge).
 */
#ifndef PORTICO_WINDOW_PLATFORM_INTERNAL_H
#define PORTICO_WINDOW_PLATFORM_INTERNAL_H

#include "portico/window/loop.h"

#include "input/event_internal.h"

/* Headless — portable, always compiled in (app_headless.c). */
bool portico_window_headless__active(void);
void portico_window_headless__close(void);
bool portico_window_headless__get_geometry(int32_t *out_width, int32_t *out_height);
void portico_window_headless__request_animation_frame(void);
void portico_window_headless__set_frame_policy(portico_window_frame_policy policy);
int portico_window_headless__post_to_main_thread(portico_window_main_thread_fn fn, void *user);

/* Wayland — implemented by wayland/run.c / wayland/state.c (Linux). */
int portico_window_run_wayland(const portico_window_opts *cfg);
void portico_window_request_animation_frame_wayland(void);
void portico_window_schedule_wake_ms_wayland(uint32_t delay_ms);
void portico_window_set_frame_policy_wayland(portico_window_frame_policy policy);
bool portico_window_get_native_surface_wayland(portico_window_surface *out);

/* Android NativeActivity — implemented by android/run.c. */
int portico_window_run_android(const portico_window_opts *cfg, bool admitted);
void portico_window_request_animation_frame_android(void);
void portico_window_schedule_wake_ms_android(uint32_t delay_ms);
void portico_window_set_frame_policy_android(portico_window_frame_policy policy);
bool portico_window_get_native_surface_android(portico_window_surface *out);

/* Win32 — implemented by win32/run.c / win32/state.c (ADR-0056). */
int portico_window_run_win32(const portico_window_opts *cfg);
void portico_window_request_animation_frame_win32(void);
void portico_window_schedule_wake_ms_win32(uint32_t delay_ms);
void portico_window_set_frame_policy_win32(portico_window_frame_policy policy);
bool portico_window_get_native_surface_win32(portico_window_surface *out);

/* Cocoa — implemented by cocoa/run.m / cocoa/state.m (ADR-0056). */
int portico_window_run_cocoa(const portico_window_opts *cfg);
void portico_window_request_animation_frame_cocoa(void);
void portico_window_schedule_wake_ms_cocoa(uint32_t delay_ms);
void portico_window_set_frame_policy_cocoa(portico_window_frame_policy policy);
bool portico_window_get_native_surface_cocoa(portico_window_surface *out);

#endif /* PORTICO_WINDOW_PLATFORM_INTERNAL_H */
