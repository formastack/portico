#ifndef PORTICO_WINDOW_WAYLAND_PACE_TRACE_H
#define PORTICO_WINDOW_WAYLAND_PACE_TRACE_H

#include "frame/display_pacer.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum wp_pace_trace_event : uint32_t {
    WP_PACE_TRACE_REQUEST,
    WP_PACE_TRACE_CALLBACK,
    WP_PACE_TRACE_TIMEOUT,
    WP_PACE_TRACE_PAINT,
    WP_PACE_TRACE_PRESENT,
    WP_PACE_TRACE_PRESENTED,
    WP_PACE_TRACE_DISCARDED,
    WP_PACE_TRACE_DECISION,
    WP_PACE_TRACE_ACQUIRE,
    WP_PACE_TRACE_SUBMISSION_STALL,
    WP_PACE_TRACE_RESIZE,
} wp_pace_trace_event;

typedef struct wp_present_times {
    int64_t surface_lock_ns;
    int64_t queue_lock_ns;
    int64_t wsi_ns;
    int64_t thread_cpu_ns;
} wp_present_times;

typedef struct wp_pace_trace_sample {
    wp_pace_trace_event event;
    int64_t now_ns;
    uint64_t pulse_token;
    union {
        uint32_t feedback_id;
        uint32_t callback_ms;
        int timeout_ms;
        struct {
            uint64_t generation;
            uint32_t width, height;
        } resize;
        struct {
            portico_window_pace_action action;
            bool request, pending, fired, damaged, forced, host_animation, ui_animation;
            portico_window_frame_policy frame_policy;
            bool has_content, input, caret, pulse_without_buffer;
            int64_t build_ns;
        } decision;
        struct {
            int64_t build_ns;
            int64_t refresh_ns;
            uint32_t coalesced;
            bool callback;
        } paint;
        struct {
            int64_t acquire_ns, resize_ns;
            int64_t record_ns;
            int64_t submit_ns;
            int64_t present_ns;
            wp_present_times times;
            int64_t host_record_ns;
            uint64_t generation;
            uint32_t width, height;
            uint32_t backing_width, backing_height;
            uint32_t result;
        } present;
        struct {
            uint32_t id;
            uint32_t flags;
            uint32_t refresh_ns;
            uint32_t nanoseconds;
            uint64_t seconds;
            uint64_t sequence;
        } presented;
    };
} wp_pace_trace_sample;

enum : uint32_t { WP_PACE_TRACE_CAPACITY = 16384 };

/* One writer per ring. The loop reads both rings only after joining the
 * presenter and disconnecting Wayland. */
typedef struct wp_pace_trace {
    uint64_t count;
    uint64_t callback_timeouts;
    uint64_t submission_stalls;
    int stream_fd_plus_one;
    const char *stream_name;
    uint64_t stream_dropped;
    wp_pace_trace_sample samples[WP_PACE_TRACE_CAPACITY];
} wp_pace_trace;

/* Optional independent reader on a connected Unix datagram socket. */
int wp_pace_trace_connect(const char *inherited_fd, int64_t clock_id);
void wp_pace_trace_send(wp_pace_trace *trace, const wp_pace_trace_sample *sample);

static inline void wp_pace_trace_add(wp_pace_trace *trace, wp_pace_trace_sample sample) {
    if (sample.event == WP_PACE_TRACE_TIMEOUT)
        trace->callback_timeouts++;
    if (sample.event == WP_PACE_TRACE_SUBMISSION_STALL)
        trace->submission_stalls++;
    trace->samples[trace->count % WP_PACE_TRACE_CAPACITY] = sample;
    trace->count++;
    if (trace->stream_fd_plus_one)
        wp_pace_trace_send(trace, &sample);
}

void wp_pace_trace_dump(const char *path, const wp_pace_trace *main_trace,
                        const wp_pace_trace *presenter, int64_t presentation_clock_id);

#endif
