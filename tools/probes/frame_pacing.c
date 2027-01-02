/* Live compositor diagnostics for skip cadence and idle wakeups (ADR-0187, ADR-0178). */
#include <portico/app.h>

#include <stdio.h>
#include <string.h>

enum : uint32_t { SECONDS = 8, PAINT_EVERY = 4 };

typedef struct {
    unsigned builds;
    unsigned skips;
    unsigned records;
} sample;

typedef struct {
    bool skip_mode;
    int64_t start_ns;
    unsigned tick;
    unsigned second;
    sample samples[SECONDS];
} probe;

static void build(portico_ui *ui, const portico_ui_input *input, void *user) {
    (void)input;
    probe *p = user;
    const int64_t now = portico_window_now_ns();
    if (p->tick == 0)
        p->start_ns = now;
    const int64_t elapsed = now - p->start_ns;
    const int64_t second_ns = 1'000'000'000;
    p->second = (unsigned)(elapsed / second_ns);
    if (p->second >= SECONDS) {
        portico_app_quit();
        return;
    }

    /* Keep UI damage constant so only the host's scheduling policy changes. */
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Frame pacing probe"});
    sample *s = &p->samples[p->second];
    s->builds++;
    if (p->skip_mode) {
        portico_window_request_animation_frame();
        if (p->tick % PAINT_EVERY != 0) {
            portico_window_set_frame_policy(PORTICO_WINDOW_FRAME_SKIP);
            s->skips++;
        }
    } else if (p->second % 2 == 0) {
        portico_window_request_animation_frame();
    } else {
        portico_window_set_frame_policy(PORTICO_WINDOW_FRAME_STATIC);
        const int64_t remaining = second_ns - elapsed % second_ns;
        portico_window_schedule_wake_ms((uint32_t)((remaining + 999'999) / 1'000'000));
    }
    p->tick++;
}

static void record(optics_gfx_encoder *encoder, float scale, void *user) {
    (void)encoder;
    (void)scale;
    probe *p = user;
    if (p->second < SECONDS)
        p->samples[p->second].records++;
}

int main(int argc, char **argv) {
    if (argc != 2 || (strcmp(argv[1], "skip") != 0 && strcmp(argv[1], "static") != 0)) {
        fprintf(stderr, "usage: %s skip|static\n", argv[0]);
        return 2;
    }
    probe p = {.skip_mode = strcmp(argv[1], "skip") == 0};
    int rc = portico_app_run(&(portico_app_opts){
        .title = "Frame pacing",
        .app_id = "org.portico.frame-pacing",
        .width = 520,
        .height = 180,
        .build = build,
        .record = record,
        .user = &p,
    });
    for (unsigned i = 0; i < SECONDS && i <= p.second; i++) {
        const sample *s = &p.samples[i];
        const char *phase = p.skip_mode ? "skip" : (i % 2 == 0 ? "animate" : "static");
        fprintf(stderr, "[%us %s] builds=%u skip_requests=%u records=%u\n", i, phase, s->builds,
                s->skips, s->records);
    }
    return rc;
}
