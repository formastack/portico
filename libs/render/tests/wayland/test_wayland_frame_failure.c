#include <portico/render.h>
/* Drive both Wayland loops through an acquire timeout, recovery and a
 * lost device. The executable interposes the gfx entry point so failure occurs
 * at the real library boundary without disrupting the host GPU. */
#include "optics_test.h"

#include <optics/gfx/canvas.h>
#include <portico/window.h>

#include <dlfcn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static atomic_uint attempts;

optics_gfx_result optics_gfx_surface_begin_frame(optics_gfx_surface *surface,
                                                 const optics_gfx_frame_begin_desc *desc,
                                                 optics_gfx_frame **out) {
    const unsigned n = atomic_fetch_add_explicit(&attempts, 1, memory_order_relaxed);
    *out = nullptr;
    if (n == 0)
        return OPTICS_GFX_ERROR_TIMEOUT;
    if (n >= 3)
        return OPTICS_GFX_ERROR_DEVICE_LOST;
    /* Let two buffers reach the compositor. It must never send a report
     * to the application for the aborted first request. */
#ifdef optics_gfx_surface_begin_frame
    extern typeof(optics_gfx_surface_begin_frame) __real_optics_gfx_surface_begin_frame;
    return __real_optics_gfx_surface_begin_frame(surface, desc, out);
#else
    void *fn = dlsym(RTLD_NEXT, "optics_gfx_surface_begin_frame");
    typeof(&optics_gfx_surface_begin_frame) begin;
    static_assert(sizeof begin == sizeof fn);
    memcpy(&begin, &fn, sizeof begin);
    return begin ? begin(surface, desc, out) : OPTICS_GFX_ERROR_BACKEND_FAILURE;
#endif
}

static void record(optics_gfx_encoder *enc, float scale, void *user) {
    (void)scale;
    (void)user;
    portico_window_request_animation_frame();
    const optics_gfx_geometry rect = optics_gfx_geom_rect((optics_gfx_rect){0, 0, 80, 60});
    const optics_gfx_brush brush = optics_gfx_brush_solid(optics_gfx_color_rgba(255, 32, 32, 255));
    optics_gfx_encoder_draw_geometry(
        enc, &(optics_gfx_encoder_draw_geometry_opts){.geom = &rect, .brush = &brush});
}

static void prepare(optics_gfx_frame *frame, optics_gfx_canvas *canvas, optics_gfx_device *device,
                    float scale, void *user) {
    (void)frame;
    (void)canvas;
    (void)device;
    (void)scale;
    (void)user;
}

static void stop(optics_gfx_device *device, void *user) {
    (void)device;
    unsigned *stops = user;
    ++*stops;
}

int main(int argc, char **argv) {
    OT_REQUIRE(argc == 2);
    OT_REQUIRE_CONFORMS();
    const bool inline_present = strcmp(argv[1], "inline") == 0;
    OT_REQUIRE(inline_present || strcmp(argv[1], "presenter") == 0);
    char directory[] = "/tmp/portico-retry-XXXXXX";
    OT_REQUIRE(mkdtemp(directory));
    char path[128];
    snprintf(path, sizeof path, "%s/pace.log", directory);
    OT_REQUIRE(setenv("PORTICO_TRACE_PACE", "1", 1) == 0);
    OT_REQUIRE(setenv("PORTICO_TRACE_PACE_FILE", path, 1) == 0);
    unsigned stops = 0;
    const int rc = portico_render_run(&(portico_render_opts){
        .title = "Optics Wayland frame failure",
        .app_id = "org.portico.frame-failure",
        .dark = true,
        .width = 160,
        .height = 120,
        .record = record,
        .prepare = inline_present ? prepare : nullptr,
        .stop = stop,
        .user = &stops,
    });
    OT_EXPECT(rc != 0);
    OT_EXPECT(stops == 1);
    OT_EXPECT(atomic_load_explicit(&attempts, memory_order_relaxed) == 4);
    FILE *trace = fopen(path, "r");
    unlink(path);
    rmdir(directory);
    OT_REQUIRE(trace != nullptr);
    char line[1024];
    bool retried = false, recovered = false;
    while (fgets(line, sizeof line, trace)) {
        recovered |= strstr(line, " present acquire_ns=") && strstr(line, " result=0");
        if (!strstr(line, " pulse=1 "))
            continue;
        retried |= strstr(line, " present acquire_ns=") && strstr(line, " result=1");
        OT_EXPECT(!strstr(line, " presented feedback="));
        OT_EXPECT(!strstr(line, " discarded feedback="));
    }
    fclose(trace);
    OT_EXPECT(retried);
    OT_EXPECT(recovered);
    return OT_REPORT();
}
