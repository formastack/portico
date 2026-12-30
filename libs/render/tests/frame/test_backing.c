/* Inject the device limits and failures that cannot safely be induced
 * on the test machine. Use real public types at the adapter boundary. */
#include "optics_test.h"
#include <optics/gfx/core.h>

static struct {
    unsigned calls;
    optics_gfx_result first, second;
    optics_gfx_surface_info actual;
} device;

static optics_gfx_result resize(optics_gfx_surface *surface, uint32_t width, uint32_t height) {
    ++device.calls;
    OT_REQUIRE(device.calls <= 2);
    device.actual.width = width > 1000 ? 1000 : width;
    device.actual.height = height;
    return device.calls == 1 ? device.first : device.second;
}

static void get_info(const optics_gfx_surface *surface, optics_gfx_surface_info *info) {
    *info = device.actual;
}

#define optics_gfx_surface_resize resize
#define optics_gfx_surface_get_info get_info
#include "frame/backing.h"
#undef optics_gfx_surface_get_info
#undef optics_gfx_surface_resize

static void test_backing_capacity(void) {
    /* Every accepted allocation must fit this request and its budget. */
    for (uint32_t n = 3; n <= 4096; ++n) {
        const uint32_t grown = portico_render_backing_axis(n - 1, n, n - 1, n - 2);
        OT_REQUIRE(grown >= n && grown - n <= 128 && grown - n <= n / 6);
        OT_REQUIRE(portico_render_backing_fits(grown, n));
        OT_REQUIRE(portico_render_backing_axis(n + 1, n, n + 1, n + 2) == n);
    }
    OT_EXPECT(portico_render_backing_axis(0, 713, 0, 0) == 713);
    OT_EXPECT(portico_render_backing_axis(900, 901, 900, 910) == 901);
    OT_EXPECT(portico_render_backing_axis(8, 9, 8, 7) == 9);
    OT_EXPECT(portico_render_backing_axis(UINT32_MAX - 2, UINT32_MAX, UINT32_MAX - 2,
                                          UINT32_MAX - 3) == UINT32_MAX);
}

static void test_resize_sequence(void) {
    portico_render_backing backing = {};
    optics_gfx_surface_info info = {.width = 920, .height = 600};
    portico_window_ticket ticket = {.crop_to_surface = true,
                                    .surface = {.width = 920, .height = 600}};
    portico_render_backing_record(&backing, &ticket);
    unsigned resizes = 0;
    /* Both axes grow, then shrink. Intermediate animation frames are
     * deliberately repeated. A new allocation must cover both axes. */
    for (int i = 0; i <= 144; ++i) {
        const unsigned step = (unsigned)(i <= 72 ? i : 144 - i);
        const uint32_t w = 640 + step * 6, h = 400 + step * 4;
        ticket.surface.width = w;
        ticket.surface.height = h;
        const portico_render_extent t = portico_render_backing_target(&ticket, &info, &backing);
        OT_REQUIRE(portico_render_backing_fits(t.width, w));
        OT_REQUIRE(portico_render_backing_fits(t.height, h));
        if (t.width != info.width || t.height != info.height)
            ++resizes;
        info.width = t.width;
        info.height = t.height;
        portico_render_backing_record(&backing, &ticket);
        portico_render_backing_record(&backing, &ticket);
        const portico_render_extent held = portico_render_backing_target(&ticket, &info, &backing);
        OT_REQUIRE(held.width == t.width && held.height == t.height);
    }
    /* Independent axis rounding needed 18 swapchains for this drag. */
    OT_EXPECT(resizes < 12);
    ticket.crop_to_surface = false;
    portico_render_backing_record(&backing, &ticket);
    OT_EXPECT(!backing.current.width && !backing.previous.height);
}

static void test_reversals(void) {
    portico_render_backing backing = {};
    optics_gfx_surface_info info = {.width = 920, .height = 600};
    portico_window_ticket ticket = {.crop_to_surface = true,
                                    .surface = {.width = 920, .height = 600}};
    portico_render_backing_record(&backing, &ticket);
    for (unsigned i = 0; i < 20; i++) {
        ticket.surface.width = i % 2 ? 880 : 960;
        ticket.surface.height = i % 2 ? 560 : 620;
        const portico_render_extent t = portico_render_backing_target(&ticket, &info, &backing);
        OT_REQUIRE(t.width == 960 && t.height == 620);
        info.width = t.width;
        info.height = t.height;
        portico_render_backing_record(&backing, &ticket);
    }
    ticket.crop_to_surface = false;
    const portico_render_extent exact = portico_render_backing_target(&ticket, &info, &backing);
    OT_EXPECT(exact.width == 880 && exact.height == 560);
}

static void test_fractional_axes(void) {
    portico_window_ticket t = {.width = 456,
                               .height = 294,
                               .fractional_viewport = true,
                               .crop_to_surface = true,
                               .surface = {.width = 570, .height = 368, .scale = 1.25f}};
    const optics_gfx_surface_info info = {.width = 624, .height = 400};
    portico_render_backing backing = {};
    /* A scale change can leave the same rounded device size. */
    portico_render_backing_record(&backing, &t);
    portico_render_extent target = portico_render_backing_target(&t, &info, &backing);
    OT_EXPECT(target.width == 624 && target.height == 368);
    t.width = 457;
    t.surface.width = 571;
    target = portico_render_backing_target(&t, &info, &backing);
    OT_EXPECT(target.width == 571 && target.height == 368);
    t.height = 296;
    t.surface.height = 370;
    target = portico_render_backing_target(&t, &info, &backing);
    OT_EXPECT(target.width == 571 && target.height == 400);
    t.width = 456;
    t.surface.width = 570;
    target = portico_render_backing_target(&t, &info, &backing);
    OT_EXPECT(target.width == 624 && target.height == 400);
}

int main(void) {
    test_backing_capacity();
    test_resize_sequence();
    test_reversals();
    test_fractional_axes();
    portico_window_ticket ticket = {.surface = {.width = 1010, .height = 560}};
    optics_gfx_surface_info info = {.width = 960, .height = 640};
    portico_render_backing backing = {.previous = {930, 560}, .current = {960, 560}};
    const portico_render_extent exact = portico_render_backing_target(&ticket, &info, &backing);
    OT_EXPECT(exact.width == 1010 && exact.height == 560);
    ticket.crop_to_surface = true;
    const portico_render_extent target = portico_render_backing_target(&ticket, &info, &backing);
    OT_REQUIRE(target.width == 1088 && target.height == 640);
    OT_REQUIRE(portico_render_backing_resize(nullptr, target, &ticket.surface, &info) ==
               OPTICS_GFX_OK);
    OT_EXPECT(device.calls == 2 && info.width == 1000 && info.height == 560);
    portico_render_backing_record(&backing, &ticket);
    portico_render_extent next = portico_render_backing_target(&ticket, &info, &backing);
    OT_EXPECT(next.width == 1000 && next.height == 560);
    ticket.surface.width = 970;
    next = portico_render_backing_target(&ticket, &info, &backing);
    OT_EXPECT(next.width == 1000 && next.height == 560);

    const optics_gfx_result errors[] = {
        OPTICS_GFX_OK,
        OPTICS_GFX_ERROR_OUT_OF_MEMORY,
        OPTICS_GFX_ERROR_OUT_OF_RANGE,
        OPTICS_GFX_ERROR_DEVICE_LOST,
        OPTICS_GFX_ERROR_SURFACE_LOST,
        OPTICS_GFX_ERROR_NATIVE_SURFACE_LOST,
        OPTICS_GFX_ERROR_BACKEND_FAILURE,
    };
    for (unsigned i = 0; i < sizeof errors / sizeof errors[0]; ++i) {
        device = (typeof(device)){.first = errors[i]};
        const bool retry = errors[i] == OPTICS_GFX_ERROR_OUT_OF_MEMORY ||
                           errors[i] == OPTICS_GFX_ERROR_OUT_OF_RANGE;
        const optics_gfx_result r =
            portico_render_backing_resize(nullptr, target, &ticket.surface, &info);
        OT_EXPECT(device.calls == (retry ? 2u : 1u));
        OT_EXPECT(r == (retry ? OPTICS_GFX_OK : errors[i]));
        if (r == OPTICS_GFX_OK) {
            OT_EXPECT(info.width == (retry ? 970u : 1000u));
            OT_EXPECT(info.height == (retry ? 560u : 640u));
        }
    }
    device = (typeof(device)){.first = OPTICS_GFX_ERROR_OUT_OF_MEMORY,
                              .second = OPTICS_GFX_ERROR_DEVICE_LOST};
    OT_EXPECT(portico_render_backing_resize(nullptr, target, &ticket.surface, &info) ==
              OPTICS_GFX_ERROR_DEVICE_LOST);
    OT_EXPECT(device.calls == 2);
    device = (typeof(device)){.first = OPTICS_GFX_ERROR_OUT_OF_MEMORY};
    ticket.surface.width = exact.width;
    OT_EXPECT(portico_render_backing_resize(nullptr, exact, &ticket.surface, &info) ==
              OPTICS_GFX_ERROR_OUT_OF_MEMORY);
    OT_EXPECT(device.calls == 1);
    return OT_REPORT();
}
