/* Stop the presenter inside the native commit bracket. The event thread
 * must still process posts, even after the submission watchdog fires. */
#include "optics_test.h"
#include <dlfcn.h>
#include <errno.h>
#include <optics/gfx/canvas.h>
#include <portico/render.h>
#include <portico/window.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static unsigned presents;
static atomic_uint replies;
static bool before_commit, after_commit;

static void respond(void *user) {
    (void)user;
    atomic_fetch_add(&replies, 1);
}

static void finish(void *user) {
    (void)user;
    portico_window_close();
}

static void delay_ms(unsigned ms) {
    struct timespec t = {.tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000};
    while (nanosleep(&t, &t) < 0 && errno == EINTR) {
    }
}

static bool responsive(void) {
    const unsigned expected = atomic_load(&replies) + 1;
    if (portico_window_post_to_main_thread(respond, nullptr) != 0)
        return false;
    for (unsigned i = 0; i < 400 && atomic_load(&replies) < expected; ++i)
        delay_ms(5);
    return atomic_load(&replies) == expected;
}

static optics_gfx_result real_present(optics_gfx_frame *frame) {
#ifdef optics_gfx_frame_present
    extern typeof(optics_gfx_frame_present) __real_optics_gfx_frame_present;
    return __real_optics_gfx_frame_present(frame);
#else
    void *fn = dlsym(RTLD_NEXT, "optics_gfx_frame_present");
    typeof(&optics_gfx_frame_present) present;
    static_assert(sizeof present == sizeof fn);
    memcpy(&present, &fn, sizeof present);
    return present ? present(frame) : OPTICS_GFX_ERROR_BACKEND_FAILURE;
#endif
}

optics_gfx_result optics_gfx_frame_present(optics_gfx_frame *frame) {
    if (++presents == 1) {
        /* Reproduce a WSI wait longer than the two-second watchdog. */
        delay_ms(2300);
        before_commit = responsive();
    }
    const optics_gfx_result r = real_present(frame);
    if (presents == 2) {
        /* A frame callback may also arrive before the presenter returns.
         * Give the compositor time to send it while the bracket is open. */
        delay_ms(150);
        after_commit = responsive();
    }
    if (presents == 3 && portico_window_post_to_main_thread(finish, nullptr) != 0)
        return OPTICS_GFX_ERROR_BACKEND_FAILURE;
    return r;
}

static void record(optics_gfx_encoder *encoder, float scale, void *user) {
    (void)encoder;
    (void)scale;
    (void)user;
    portico_window_request_animation_frame();
}

int main(void) {
    OT_REQUIRE_CONFORMS();
    char directory[] = "/tmp/portico-slow-present-XXXXXX";
    OT_REQUIRE(mkdtemp(directory));
    char path[128];
    snprintf(path, sizeof path, "%s/pace.log", directory);
    OT_REQUIRE(setenv("PORTICO_TRACE_PACE", "1", 1) == 0);
    OT_REQUIRE(setenv("PORTICO_TRACE_PACE_FILE", path, 1) == 0);
    const int result = portico_render_run(&(portico_render_opts){
        .title = "Portico delayed presentation",
        .app_id = "org.portico.slow-present",
        .width = 160,
        .height = 120,
        .record = record,
    });
    /* The renderer joins the worker before returning. */
    OT_EXPECT(result == 0);
    OT_EXPECT(presents >= 3);
    OT_EXPECT(before_commit);
    OT_EXPECT(after_commit);
    OT_EXPECT(atomic_load(&replies) == 2);
    FILE *trace = fopen(path, "r");
    unlink(path);
    rmdir(directory);
    OT_REQUIRE(trace);
    bool first_callback = false;
    unsigned stalls = 0;
    char line[1024];
    while (fgets(line, sizeof line, trace)) {
        first_callback |= strstr(line, " pulse=1 callback ") != nullptr;
        if (strstr(line, " submission_stall ")) {
            OT_EXPECT(strstr(line, " pulse=1 submission_stall limit_ms=2000") != nullptr);
            stalls++;
        }
        OT_EXPECT(!strstr(line, " timeout poll_ms="));
    }
    fclose(trace);
    OT_EXPECT(first_callback);
    OT_EXPECT(stalls == 1);
    return OT_REPORT();
}
