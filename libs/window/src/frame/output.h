#ifndef PORTICO_WINDOW_OUTPUT_H
#define PORTICO_WINDOW_OUTPUT_H
#include <portico/window/presentation.h>
/* Decide whether a present failure reported for display grant `aborted` must
 * cancel the grant the event loop is waiting on.
 *
 * A grant requested on the UI thread only reaches the compositor with the
 * presenter's next successful commit. When a present fails, the grant it
 * carried is stranded and the loop would wait for a pulse that never comes —
 * unless a *later* packet carrying the same grant has already committed it,
 * or the loop has since moved on to a newer grant. Cancelling in either of
 * those cases would drop a live grant and stall the cadence instead.
 *
 * `pending` / `pending_token`: the loop's outstanding grant; `committed`: the
 * newest token the presenter has successfully committed. Pure, so the race is
 * unit-testable without a compositor. */
[[nodiscard]] static inline bool portico_window_pulse_abort_applies(bool pending,
                                                                    uint64_t pending_token,
                                                                    uint64_t aborted,
                                                                    uint64_t committed) {
    return pending && aborted != 0 && pending_token == aborted && committed < aborted;
}

/* With no UI consumer a skipped paint must leave the accumulated edges
 * for the next frame callback, including its elapsed time. */
static inline bool output_frame_only(const portico_window_opts *cfg) {
    return cfg->frame && !(cfg->ui && cfg->ui->frame);
}

static inline bool output_content(const portico_window_opts *cfg) {
    return cfg->frame || (cfg->presenter && cfg->presenter->has_content);
}
static inline bool output_threaded(const portico_window_opts *cfg) {
    return cfg->presenter && cfg->presenter->threaded;
}
static inline portico_window_result output_attach(const portico_window_opts *cfg,
                                                  const portico_window_surface *surface,
                                                  const portico_window_ui_services *services,
                                                  bool dark) {
    const portico_window_presenter *p = cfg->presenter;
    if (p)
        return p->configure(p->user, surface, services, dark);
    return !cfg->attach || cfg->attach(cfg->user, surface) ? PORTICO_WINDOW_OK
                                                           : PORTICO_WINDOW_FAILED;
}
static inline portico_window_result output_detach(const portico_window_opts *cfg) {
    if (cfg->presenter)
        return cfg->presenter->detach(cfg->presenter->user);
    if (cfg->detach)
        cfg->detach(cfg->user);
    return PORTICO_WINDOW_OK;
}
static inline void output_shutdown(const portico_window_opts *cfg) {
    if (cfg->presenter)
        cfg->presenter->shutdown(cfg->presenter->user);
}
static inline bool output_publish(const portico_window_opts *cfg,
                                  const portico_window_ticket *ticket) {
    return !cfg->presenter || cfg->presenter->publish(cfg->presenter->user, ticket);
}
static inline const portico_window_ticket *output_claim(const portico_window_opts *cfg,
                                                        const portico_window_ticket *fallback) {
    return cfg->presenter ? cfg->presenter->claim(cfg->presenter->user) : fallback;
}
static inline portico_window_result output_draw(const portico_window_opts *cfg,
                                                const portico_window_ticket *ticket,
                                                const portico_window_input *input,
                                                const portico_window_commit *commit,
                                                portico_window_timing *timing) {
    if (!ticket)
        return PORTICO_WINDOW_FAILED;
    if (cfg->presenter)
        return cfg->presenter->draw(cfg->presenter->user, commit, timing);
    if (commit)
        commit->begin(commit->user, ticket->surface.width, ticket->surface.height);
    bool ok = !cfg->frame || cfg->frame(cfg->user, &ticket->surface, input);
    if (commit)
        commit->end(commit->user, ok);
    return ok ? PORTICO_WINDOW_OK : PORTICO_WINDOW_FAILED;
}
#endif
