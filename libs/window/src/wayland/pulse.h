#ifndef PORTICO_WINDOW_WAYLAND_PULSE_H
#define PORTICO_WINDOW_WAYLAND_PULSE_H

#include <stdatomic.h>
#include <stdint.h>

/* Feedback belongs to the request, even if the compositor answers it
 * several callbacks later. Reuse holes before evicting the oldest request
 * stranded by a failed commit. Only the event thread owns this table. */
enum : uint32_t { WP_MAX_PENDING_PRESENTATION_FEEDBACK = 16 };
typedef struct wp_feedback_slot {
    struct wp_presentation_feedback *object;
    uint64_t token;
} wp_feedback_slot;

[[nodiscard]] static inline struct wp_presentation_feedback *
wp_feedback_track(wp_feedback_slot *slots, struct wp_presentation_feedback *object,
                  uint64_t token) {
    wp_feedback_slot *slot = slots;
    for (unsigned i = 0; i < WP_MAX_PENDING_PRESENTATION_FEEDBACK; ++i) {
        if (!slots[i].object) {
            slot = &slots[i];
            break;
        }
        if (slots[i].token < slot->token)
            slot = &slots[i];
    }
    struct wp_presentation_feedback *old = slot->object;
    *slot = (wp_feedback_slot){object, token};
    return old;
}

[[nodiscard]] static inline uint64_t
wp_feedback_take(wp_feedback_slot *slots, const struct wp_presentation_feedback *object) {
    for (unsigned i = 0; i < WP_MAX_PENDING_PRESENTATION_FEEDBACK; ++i) {
        if (slots[i].object == object) {
            const uint64_t token = slots[i].token;
            slots[i] = (wp_feedback_slot){};
            return token;
        }
    }
    return 0;
}

/* An abandoned request would otherwise be delivered with the next
 * buffer. Only a uniquely owned grant that never reached commit qualifies. */
[[nodiscard]] static inline struct wp_presentation_feedback *
wp_feedback_abort(wp_feedback_slot *slots, uint64_t aborted, uint64_t abortable) {
    if (!aborted || aborted != abortable)
        return nullptr;
    for (unsigned i = 0; i < WP_MAX_PENDING_PRESENTATION_FEEDBACK; ++i) {
        if (slots[i].token == aborted) {
            struct wp_presentation_feedback *object = slots[i].object;
            slots[i] = (wp_feedback_slot){};
            return object;
        }
    }
    return nullptr;
}

/* A frame request travels with a later surface commit. Poll at most one
 * callback period apart while the renderer prepares that commit. */
enum : uint32_t { WP_FRAME_CALLBACK_TIMEOUT_MS = 200, WP_FRAME_SUBMISSION_TIMEOUT_MS = 2000 };

typedef struct wp_pulse_watchdog {
    int64_t deadline_ns, submission_limit_ns; /* event thread only */
    _Atomic(uint64_t) committed_token;
    _Atomic(int64_t) committed_ns;
} wp_pulse_watchdog;

typedef enum wp_pulse_status : uint32_t {
    WP_PULSE_WAIT,
    WP_PULSE_SUBMISSION_TIMEOUT,
    WP_PULSE_CALLBACK_TIMEOUT,
} wp_pulse_status;

static inline void wp_pulse_requested(wp_pulse_watchdog *w, int64_t now) {
    w->deadline_ns = now + WP_FRAME_CALLBACK_TIMEOUT_MS * INT64_C(1000000);
    w->submission_limit_ns = now + WP_FRAME_SUBMISSION_TIMEOUT_MS * INT64_C(1000000);
}

/* Single presenter. Publish the time before the token, once per grant.
 * An obsolete packet cannot postpone a newer grant or renew a live one. */
static inline void wp_pulse_committed(wp_pulse_watchdog *w, uint64_t token, int64_t now) {
    if (token <= atomic_load_explicit(&w->committed_token, memory_order_relaxed))
        return;
    atomic_store_explicit(&w->committed_ns, now, memory_order_relaxed);
    atomic_store_explicit(&w->committed_token, token, memory_order_release);
}

/* Only the event thread issues tokens. While checking the current token it
 * cannot have published any later ticket, so a matching timestamp is stable.
 * A bufferless commit is immediate and needs no presenter observation. */
[[nodiscard]] static inline wp_pulse_status wp_pulse_check(wp_pulse_watchdog *w,
                                                           uint64_t paint_token, int64_t now) {
    if (!w->deadline_ns || now < w->deadline_ns)
        return WP_PULSE_WAIT;
    if (paint_token) {
        const int64_t period = WP_FRAME_CALLBACK_TIMEOUT_MS * INT64_C(1000000);
        if (atomic_load_explicit(&w->committed_token, memory_order_acquire) != paint_token) {
            w->deadline_ns = now + period;
            /* A slow acquire or WSI call still owns the grant. Warn once,
             * keep polling and let the worker report success or failure. */
            if (w->submission_limit_ns && now >= w->submission_limit_ns) {
                w->submission_limit_ns = 0;
                return WP_PULSE_SUBMISSION_TIMEOUT;
            }
            if (w->submission_limit_ns && w->deadline_ns > w->submission_limit_ns)
                w->deadline_ns = w->submission_limit_ns;
            return WP_PULSE_WAIT;
        }
        w->deadline_ns = atomic_load_explicit(&w->committed_ns, memory_order_relaxed) + period;
        if (now < w->deadline_ns)
            return WP_PULSE_WAIT;
    }
    return WP_PULSE_CALLBACK_TIMEOUT;
}

#endif
