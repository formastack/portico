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

/// Per-frame rendering and pacing policy for hosts with custom frame content
/// (ADR-0008). Consumed once per frame and reset to [`FramePolicy::Present`];
/// re-issue on every frame that should skip rendering. Any user input, resize
/// or scale change, or UI damage overrides `Skip` and `Static` and forces a
/// real present.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub enum FramePolicy {
    /// Render and present this frame normally (default).
    #[default]
    Present,
    /// Skip rendering and presentation for this frame while keeping the
    /// active-rate pacing cadence alive (for hosts pacing on an external
    /// cadence without dropping to idle). A fresh [`request_animation_frame`]
    /// does not veto `Skip`.
    Skip,
    /// Skip rendering and presentation for this frame and allow the pacer to
    /// decay toward idle / quiescent pacing. A fresh [`request_animation_frame`]
    /// overrides `Static`.
    Static,
}

impl FramePolicy {
    fn raw(self) -> sys::portico_window_frame_policy {
        match self {
            FramePolicy::Present => sys::portico_window_frame_policy::PORTICO_WINDOW_FRAME_PRESENT,
            FramePolicy::Skip => sys::portico_window_frame_policy::PORTICO_WINDOW_FRAME_SKIP,
            FramePolicy::Static => sys::portico_window_frame_policy::PORTICO_WINDOW_FRAME_STATIC,
        }
    }
}

/// Declare the rendering and pacing policy for the current frame (ADR-0008).
///
/// Call from the **build** callback; consumed once and reset to
/// [`FramePolicy::Present`]. Thread-affine to the active window loop; no-op
/// outside an active app or for hosts without custom frame content.
pub fn set_frame_policy(policy: FramePolicy) {
    // SAFETY: thread-affine value setter; safe no-op outside an active loop.
    unsafe { sys::portico_window_set_frame_policy(policy.raw()) };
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
