use crate::sys;

/// Monotonic clock in nanoseconds (`portico_window_now_ns`).
///
/// Uses the same clock as window's pacing deadlines and wake timers
/// (`CLOCK_MONOTONIC` on POSIX, `QueryPerformanceCounter` on Windows). Only
/// differences are meaningful; the epoch is unspecified. Safe to call from any
/// thread, with or without an active application loop.
#[must_use]
pub fn now_ns() -> i64 {
    // SAFETY: pure thread-safe monotonic clock read.
    unsafe { sys::portico_window_now_ns() }
}

/// Request one more frame at window's active animation cadence.
///
/// Call this during a build or record callback while host-owned, time-based
/// content is moving. Repeating it every frame sustains the animation; once
/// requests stop, window can return to its low-power idle cadence. Calls outside
/// an active `portico_app::Application::run` are harmless no-ops.
pub fn request_animation_frame() {
    unsafe { sys::portico_window_request_animation_frame() };
}

/// Schedule a one-shot wake of the event loop after at most `delay_ms`
/// milliseconds (Optics ADR-0178). Ideal for demand-driven caret blink flips
/// and idle autosave deadlines while keeping idle CPU at 0%.
pub fn schedule_wake_ms(delay_ms: u32) {
    unsafe { sys::portico_window_schedule_wake_ms(delay_ms) };
}

/// Declare the current frame's host canvas content static.
///
/// Recorded host content is opaque to ui, so the backend normally
/// keeps painting every scheduled frame — including a full clear to the
/// theme background. When the host knows its scene is pixel-identical to
/// what is already on screen (a paused animation, a settled audio
/// visualizer), this call lets the backend skip the entire
/// record → clear → submit → present cycle: no swapchain image is
/// committed and the GPU does no host work, unloading the compositor
/// exactly like a host without a record callback.
///
/// The declaration covers one frame only and must be re-issued every frame
/// it applies to — call it from the **build** callback (build runs on every
/// scheduled frame, including skipped ones; a declaration made in record is
/// cleared with the first skipped frame and the cadence bounces back).
/// Any user input, a resize or buffer-scale change, a following
/// [`request_animation_frame`], or ui-reported chrome damage forces the
/// next frame to present again.
///
/// While static, the backend keeps a low idle tick (~4 Hz) so build (and
/// record, when it chooses) still run and the host can resume animating on
/// its own. No-op without an active app or without a record callback.
pub fn record_mark_static() {
    unsafe { sys::portico_window_record_mark_static() };
}

/// Skips this frame's render/present while keeping the active-rate cadence.
///
/// The host promises the canvas content is unchanged from the last
/// *presented* frame but is still streaming — the media-cadence pattern:
/// a 30 fps visualizer on a 60 Hz display renders on its stage ticks and
/// declares skip on the in-between frames while calling
/// [`request_animation_frame`] as usual. Only the begin → clear → record →
/// present work for this frame is suppressed; the next deadline stays armed
/// at the active rate (no decay to the ~4 Hz idle tick).
///
/// Mutually exclusive per frame with [`record_mark_static`] (skip wins for
/// rendering only when the static path would also have skipped; prefer
/// declaring exactly one). Unlike [`record_mark_static`], a fresh
/// [`request_animation_frame`] does **not** veto this declaration — the two
/// together are precisely the streaming shape. Any user input, a resize or
/// buffer-scale change, or ui-reported chrome damage still forces a real
/// present. Call from the **build** callback; consumed once, re-issue every
/// frame it applies to. No-op without an active app or without a record
/// callback.
pub fn request_frame_skip_render() {
    unsafe { sys::portico_window_request_frame_skip_render() };
}

// =====================================================================
//  Cross-thread wakeup (window/loop.h — the ONLY thread-safe window entry point)
// =====================================================================

/// Post a closure from any thread to a native loop or headless session.
///
/// An accepted closure runs exactly once on the target thread, including
/// during shutdown. A rejected closure is dropped here. The call can fail
/// when there is no unambiguous live target or allocation fails. Panics in
/// posted work are isolated from the native loop.
pub fn post_to_main_thread<F: FnOnce() + Send + 'static>(f: F) -> bool {
    extern "C" fn trampoline<F: FnOnce() + Send + 'static>(user: *mut std::ffi::c_void) {
        // SAFETY: C invokes an accepted callback exactly once on its owner.
        let job = unsafe { Box::from_raw(user.cast::<F>()) };
        if let Err(payload) = std::panic::catch_unwind(std::panic::AssertUnwindSafe(job)) {
            // A user-defined panic payload can itself panic when dropped.
            if let Err(nested) =
                std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| drop(payload)))
            {
                std::mem::forget(nested);
            }
        }
    }
    let raw = Box::into_raw(Box::new(f));
    let accepted =
        unsafe { sys::portico_window_post_to_main_thread(Some(trampoline::<F>), raw.cast()) } == 0;
    if !accepted {
        // SAFETY: rejection leaves ownership with the caller.
        drop(unsafe { Box::from_raw(raw) });
    }
    accepted
}
