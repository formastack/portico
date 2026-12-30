/* A quiet host must recover a lost publication without input or a GPU. */
#include "optics_test.h"
#include <portico/window.h>
#include <portico/window/presentation.h>
#include <stdatomic.h>
#include <time.h>

static uint64_t first_token;
static portico_window_ticket replacement;
static atomic_bool ready, closing, replied;
static bool close_requested, post_resolved;
static unsigned empty_claims;

static portico_window_result configure(void *user, const portico_window_surface *surface,
                                       const portico_window_ui_services *services, bool dark) {
    return PORTICO_WINDOW_OK;
}

static bool publish(void *user, const portico_window_ticket *ticket) {
    if (!first_token) {
        /* Lose the first publication. Even the watchdog's second claim must
         * return empty until the event thread publishes a fresh grant. */
        first_token = ticket->pulse_token;
        return first_token != 0;
    }
    if (replacement.pulse_token || ticket->pulse_token <= first_token)
        return false;
    replacement = *ticket;
    atomic_store(&ready, true);
    return true;
}

static const portico_window_ticket *claim(void *user) {
    if (atomic_exchange(&ready, false))
        return &replacement;
    ++empty_claims;
    return nullptr;
}

static void request_close(void *user) {
    close_requested = true;
    portico_window_request_animation_frame();
}

static void frame(void *user, const portico_window_input *input, portico_window_ui_frame *out) {
    if (close_requested) {
        /* The normal wakeup drain has already returned. A post accepted
         * from now on must run during teardown before the worker is joined. */
        portico_window_close();
        atomic_store(&closing, true);
    }
}

static void reply(void *user) {
    atomic_store(&replied, true);
}

static bool await_flag(const atomic_bool *flag) {
    for (unsigned i = 0; i < 400 && !atomic_load(flag); ++i)
        nanosleep(&(struct timespec){.tv_nsec = 5000000}, nullptr);
    return atomic_load(flag);
}

static portico_window_result draw(void *user, const portico_window_commit *commit,
                                  portico_window_timing *timing) {
    if (portico_window_post_to_main_thread(request_close, nullptr) || !await_flag(&closing))
        return PORTICO_WINDOW_FAILED;
    const int posted = portico_window_post_to_main_thread(reply, nullptr);
    post_resolved = posted == -1 || (posted == 0 && await_flag(&replied));
    /* Closing before acquiring a buffer. No native commit took place. */
    return PORTICO_WINDOW_RETRY;
}

static portico_window_result detach(void *user) {
    return PORTICO_WINDOW_OK;
}

static void shutdown(void *user) {}

int main(void) {
    OT_REQUIRE_CONFORMS();
    const portico_window_ui_host ui = {.frame = frame};
    const portico_window_presenter presenter = {.threaded = true,
                                                .has_content = false,
                                                .configure = configure,
                                                .publish = publish,
                                                .claim = claim,
                                                .draw = draw,
                                                .detach = detach,
                                                .shutdown = shutdown};
    const int result = portico_window_run(
        &(portico_window_opts){.title = "Portico presenter", .ui = &ui, .presenter = &presenter});
    OT_EXPECT(result == 0);
    OT_EXPECT(empty_claims >= 2);
    OT_EXPECT(first_token && replacement.pulse_token > first_token);
    OT_EXPECT(post_resolved);
    return OT_REPORT();
}
