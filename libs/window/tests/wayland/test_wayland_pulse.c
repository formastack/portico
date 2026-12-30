#include "optics_test.h"
#include "wayland/pulse.h"

#include <pthread.h>

static constexpr int64_t ms = 1000000;

static void *finish_first_frame(void *arg) {
    wp_pulse_watchdog *w = arg;
    wp_pulse_committed(w, 1, 229 * ms);
    return nullptr;
}

struct wp_presentation_feedback {
    unsigned id;
};

static void out_of_order_feedback(void) {
    wp_feedback_slot slots[WP_MAX_PENDING_PRESENTATION_FEEDBACK] = {};
    struct wp_presentation_feedback objects[WP_MAX_PENDING_PRESENTATION_FEEDBACK + 2] = {};
    for (unsigned i = 0; i < WP_MAX_PENDING_PRESENTATION_FEEDBACK; ++i)
        OT_EXPECT(!wp_feedback_track(slots, &objects[i], i + 1));

    /* Grant #1 is delayed. Completing #3 frees a slot for the next grant. */
    OT_EXPECT(wp_feedback_take(slots, &objects[2]) == 3);
    OT_EXPECT(!wp_feedback_track(slots, &objects[WP_MAX_PENDING_PRESENTATION_FEEDBACK], 100));
    OT_EXPECT(wp_feedback_take(slots, &objects[0]) == 1);
    OT_EXPECT(wp_feedback_take(slots, &objects[0]) == 0);
    /* A recycled object identity has its own token. Only a full table
     * evicts a request, and the oldest remaining token is now #2. */
    OT_EXPECT(!wp_feedback_track(slots, &objects[0], 101));
    OT_EXPECT(wp_feedback_track(slots, &objects[WP_MAX_PENDING_PRESENTATION_FEEDBACK + 1], 102) ==
              &objects[1]);
    OT_EXPECT(wp_feedback_take(slots, &objects[1]) == 0);
    OT_EXPECT(wp_feedback_take(slots, &objects[0]) == 101);

    /* Late abort for a previous grant and a commit already under way
     * both leave the compositor's report observable. */
    OT_EXPECT(!wp_feedback_abort(slots, 4, 102));
    OT_EXPECT(wp_feedback_take(slots, &objects[3]) == 4);
    OT_EXPECT(!wp_feedback_abort(slots, 100, 0));
    OT_EXPECT(wp_feedback_take(slots, &objects[WP_MAX_PENDING_PRESENTATION_FEEDBACK]) == 100);
    OT_EXPECT(wp_feedback_abort(slots, 102, 102) ==
              &objects[WP_MAX_PENDING_PRESENTATION_FEEDBACK + 1]);
    OT_EXPECT(!wp_feedback_abort(slots, 102, 102));
}

int main(void) {
    out_of_order_feedback();
    wp_pulse_watchdog w = {};
    /* First frame in the software-rendered soak returns from WSI at 229 ms.
     * The poll at 200 ms must leave its callback intact. */
    wp_pulse_requested(&w, 0);
    OT_EXPECT(wp_pulse_check(&w, 1, 200 * ms) == WP_PULSE_WAIT);
    OT_EXPECT(w.deadline_ns == 400 * ms);
    wp_pulse_committed(&w, 1, 229 * ms);
    OT_EXPECT(wp_pulse_check(&w, 1, 400 * ms) == WP_PULSE_WAIT);
    OT_EXPECT(w.deadline_ns == 429 * ms);
    wp_pulse_committed(&w, 1, 409 * ms);
    OT_EXPECT(wp_pulse_check(&w, 1, 429 * ms - 1) == WP_PULSE_WAIT);
    OT_EXPECT(wp_pulse_check(&w, 1, 429 * ms) == WP_PULSE_CALLBACK_TIMEOUT);

    /* Cancellation and late completion cannot revive or time out a new grant. */
    wp_pulse_requested(&w, 500 * ms);
    w.deadline_ns = 0;
    wp_pulse_committed(&w, 2, 730 * ms);
    OT_EXPECT(wp_pulse_check(&w, 2, 1000 * ms) == WP_PULSE_WAIT);
    wp_pulse_requested(&w, 1000 * ms);
    OT_EXPECT(wp_pulse_check(&w, 3, 1200 * ms) == WP_PULSE_WAIT);
    OT_EXPECT(wp_pulse_check(&w, 3, 2999 * ms) == WP_PULSE_WAIT);
    OT_EXPECT(w.deadline_ns == 3000 * ms);
    OT_EXPECT(wp_pulse_check(&w, 3, 3000 * ms) == WP_PULSE_SUBMISSION_TIMEOUT);

    /* A blocked present still owns the request. The warning is one-shot,
     * polling stays finite and a late success gets its full callback time. */
    OT_EXPECT(w.deadline_ns == 3200 * ms);
    OT_EXPECT(wp_pulse_check(&w, 3, 3200 * ms) == WP_PULSE_WAIT);
    OT_EXPECT(w.deadline_ns == 3400 * ms);
    wp_pulse_committed(&w, 3, 3300 * ms);
    OT_EXPECT(wp_pulse_check(&w, 3, 3400 * ms) == WP_PULSE_WAIT);
    OT_EXPECT(w.deadline_ns == 3500 * ms);
    OT_EXPECT(wp_pulse_check(&w, 3, 3500 * ms) == WP_PULSE_CALLBACK_TIMEOUT);

    wp_pulse_requested(&w, 3600 * ms);
    OT_EXPECT(wp_pulse_check(&w, 4, 5600 * ms) == WP_PULSE_SUBMISSION_TIMEOUT);

    /* An immediate bufferless commit has no worker to report completion. */
    wp_pulse_requested(&w, 5700 * ms);
    OT_EXPECT(wp_pulse_check(&w, 0, 5900 * ms - 1) == WP_PULSE_WAIT);
    OT_EXPECT(wp_pulse_check(&w, 0, 5900 * ms) == WP_PULSE_CALLBACK_TIMEOUT);
    /* Race an actual deadline with the worker. A missed publication
     * schedules another check, a matching token exposes its timestamp. */
    wp_pulse_watchdog raced = {};
    wp_pulse_requested(&raced, 0);
    pthread_t presenter;
    if (pthread_create(&presenter, nullptr, finish_first_frame, &raced) != 0)
        return 1;
    OT_EXPECT(wp_pulse_check(&raced, 1, 250 * ms) == WP_PULSE_WAIT);
    OT_EXPECT(raced.deadline_ns == 450 * ms || raced.deadline_ns == 429 * ms);
    OT_EXPECT(pthread_join(presenter, nullptr) == 0);
    OT_EXPECT(wp_pulse_check(&raced, 1, 450 * ms) == WP_PULSE_CALLBACK_TIMEOUT);
    return OT_REPORT();
}
