/* test_surface_geometry.c — surface geometry always describes its buffer (ADR-0178).
 *
 * The Wayland backend stages buffer scale / viewport destination / opaque
 * region only with the present of the buffer they describe. These cases pin
 * the value rules that make every such commit legal:
 *   - integer scaling: the buffer is exactly logical * scale, so it is always a
 *     multiple of the buffer scale (wl_surface v6 `invalid_size` otherwise);
 *   - fractional scaling: round(logical * scale) mapped through a viewport;
 *   - a larger allocation can expose just the pixels rendered at its origin;
 *   - a swapchain at an unexpected extent is reconciled to legal geometry
 *     rather than committed under state it contradicts.
 */

#include "frame/surface_geometry.h"
#include "optics_test.h"

static void test_integer_scale_is_an_exact_multiple(void) {
    const portico_window_surface_geometry g =
        portico_window_surface_geometry_for(1001, 701, 2.0f, false);
    OT_EXPECT(g.buffer_scale == 2);
    OT_EXPECT(!g.viewport);
    OT_EXPECT(g.buffer_w == 2002u && g.buffer_h == 1402u);
    OT_EXPECT(g.logical_w == 1001 && g.logical_h == 701);
    OT_EXPECT(portico_window_surface_geometry_describes(&g, 2002u, 1402u));

    /* A non-integer scale without a viewport rounds to an integer buffer
     * scale and stays an exact multiple. */
    const portico_window_surface_geometry r =
        portico_window_surface_geometry_for(1001, 701, 1.5f, false);
    OT_EXPECT(r.buffer_scale == 2);
    OT_EXPECT(r.buffer_w % 2u == 0 && r.buffer_h % 2u == 0);
}

static void test_fractional_scale_maps_through_viewport(void) {
    const portico_window_surface_geometry g =
        portico_window_surface_geometry_for(1001, 701, 1.25f, true);
    OT_EXPECT(g.viewport);
    OT_EXPECT(g.buffer_scale == 1);
    OT_EXPECT(g.buffer_w == 1251u); /* round(1251.25) */
    OT_EXPECT(g.buffer_h == 876u);  /* round(876.25)  */
    OT_EXPECT(g.logical_w == 1001 && g.logical_h == 701);
    OT_EXPECT(portico_window_surface_geometry_describes(&g, 1251u, 876u));
}

static void test_degenerate_inputs_clamp(void) {
    const portico_window_surface_geometry z =
        portico_window_surface_geometry_for(0, -5, 0.0f, false);
    OT_EXPECT(z.logical_w == 1 && z.logical_h == 1);
    OT_EXPECT(z.buffer_scale == 1 && z.buffer_w == 1u && z.buffer_h == 1u);
    const portico_window_surface_geometry n =
        portico_window_surface_geometry_for(100, 100, __builtin_nanf(""), true);
    OT_EXPECT(n.buffer_w == 100u && n.buffer_h == 100u);
}

/* The bug class: an old-scale buffer committed under the new scale. A 1x
 * buffer of 1001x701 is NOT a legal 2x buffer. */
static void test_old_buffer_is_not_described_by_new_scale(void) {
    const portico_window_surface_geometry at2 =
        portico_window_surface_geometry_for(1001, 701, 2.0f, false);
    OT_EXPECT(!portico_window_surface_geometry_describes(&at2, 1001u, 701u));
    const portico_window_surface_geometry at1 =
        portico_window_surface_geometry_for(1001, 701, 1.0f, false);
    OT_EXPECT(portico_window_surface_geometry_describes(&at1, 1001u, 701u));
    /* A resize: the old-size buffer is not the new geometry's buffer. */
    const portico_window_surface_geometry big =
        portico_window_surface_geometry_for(1200, 800, 1.25f, true);
    OT_EXPECT(!portico_window_surface_geometry_describes(&big, 1251u, 876u));
}

static void test_reconcile_against_actual_extent(void) {
    const portico_window_surface_geometry want =
        portico_window_surface_geometry_for(1001, 701, 2.0f, false);

    /* Expected extent: unchanged. */
    portico_window_surface_geometry g =
        portico_window_surface_geometry_reconcile(want, 2002u, 1402u);
    OT_EXPECT(portico_window_surface_geometry_equal(&g, &want));

    /* A multiple of the scale: keep the scale, the surface follows the buffer. */
    g = portico_window_surface_geometry_reconcile(want, 1800u, 1200u);
    OT_EXPECT(g.buffer_scale == 2 && g.logical_w == 900 && g.logical_h == 600);
    OT_EXPECT(portico_window_surface_geometry_describes(&g, 1800u, 1200u));

    /* Not a multiple (recreation stuck at the old 1x extent): fall back to
     * scale 1 instead of committing an illegal buffer. */
    g = portico_window_surface_geometry_reconcile(want, 1001u, 701u);
    OT_EXPECT(g.buffer_scale == 1 && g.logical_w == 1001 && g.logical_h == 701);
    OT_EXPECT(portico_window_surface_geometry_describes(&g, 1001u, 701u));

    /* Viewport mode maps any buffer onto the wanted logical size. */
    const portico_window_surface_geometry frac =
        portico_window_surface_geometry_for(1001, 701, 1.25f, true);
    g = portico_window_surface_geometry_reconcile(frac, 1001u, 701u);
    OT_EXPECT(g.viewport && g.buffer_scale == 1);
    OT_EXPECT(g.logical_w == 1001 && g.logical_h == 701);
    OT_EXPECT(g.buffer_w == 1001u && g.buffer_h == 701u);
    OT_EXPECT(portico_window_surface_geometry_describes(&g, 1001u, 701u));

    /* An unknown (zero) extent keeps the wanted geometry. */
    g = portico_window_surface_geometry_reconcile(want, 0u, 0u);
    OT_EXPECT(portico_window_surface_geometry_equal(&g, &want));
}

static void test_crop_retains_requested_pixels(void) {
    const portico_window_surface_geometry want =
        portico_window_surface_geometry_for(1001, 701, 2.0f, false);
    /* Exact allocation keeps integer scaling. Either axis may have padding,
     * including an odd number of pixels at an even scale. */
    portico_window_surface_geometry g = portico_window_surface_geometry_crop(want, 2002, 1402);
    OT_EXPECT(portico_window_surface_geometry_equal(&g, &want));
    g = portico_window_surface_geometry_crop(want, 2003, 1402);
    OT_EXPECT(g.buffer_scale == 1 && g.viewport);
    OT_EXPECT(g.logical_w == 1001 && g.logical_h == 701);
    OT_EXPECT(g.content_w == 2002 && g.content_h == 1402);
    OT_EXPECT(portico_window_surface_geometry_describes(&g, 2003, 1402));
    OT_EXPECT(!portico_window_surface_geometry_describes(&g, 2002, 1402));
    g = portico_window_surface_geometry_crop(want, 2002, 1403);
    OT_EXPECT(g.content_w == 2002 && g.content_h == 1402);
    OT_EXPECT(portico_window_surface_geometry_describes(&g, 2002, 1403));

    /* A clamp in just one axis cannot be repaired with a source crop. */
    g = portico_window_surface_geometry_crop(want, 2010, 1400);
    OT_EXPECT(!g.viewport && g.buffer_scale == 2 && g.logical_w == 1005 && g.logical_h == 700);
    OT_EXPECT(g.content_w == 2010 && g.content_h == 1400);
}

static void test_crop_changes_without_changing_buffer_or_destination(void) {
    const portico_window_surface_geometry want =
        portico_window_surface_geometry_for(1001, 701, 1.25f, true);
    const portico_window_surface_geometry cropped =
        portico_window_surface_geometry_crop(want, 1400, 1000);
    OT_EXPECT(cropped.content_w == 1251 && cropped.content_h == 876);
    OT_EXPECT(cropped.logical_w == 1001 && cropped.logical_h == 701);
    OT_EXPECT(portico_window_surface_geometry_describes(&cropped, 1400, 1000));

    /* A bufferless commit after a failed present must restore the previous
     * source even if both old and new states use the same destination. */
    const portico_window_surface_geometry full =
        portico_window_surface_geometry_reconcile(want, 1400, 1000);
    OT_EXPECT(!portico_window_surface_geometry_cropped(&full));
    OT_EXPECT(!portico_window_surface_geometry_equal(&full, &cropped));
    portico_window_surface_geometry changed = cropped;
    ++changed.content_w;
    OT_EXPECT(!portico_window_surface_geometry_equal(&changed, &cropped));
    changed = cropped;
    ++changed.content_h;
    OT_EXPECT(!portico_window_surface_geometry_equal(&changed, &cropped));
    changed.content_h = 1001;
    OT_EXPECT(!portico_window_surface_geometry_describes(&changed, 1400, 1000));
    changed = cropped;
    changed.viewport = false;
    OT_EXPECT(!portico_window_surface_geometry_describes(&changed, 1400, 1000));
}

static void test_crop_source_range(void) {
    constexpr int32_t limit = INT32_MAX / 256;
    portico_window_surface_geometry want =
        portico_window_surface_geometry_for(limit, limit, 1.0f, false);
    OT_EXPECT(portico_window_surface_geometry_can_crop(&want));
    portico_window_surface_geometry g =
        portico_window_surface_geometry_crop(want, limit + 1, limit);
    OT_EXPECT(portico_window_surface_geometry_cropped(&g));
    OT_EXPECT(portico_window_surface_geometry_describes(&g, limit + 1, limit));
    want = portico_window_surface_geometry_for(limit + 1, 1, 1.0f, false);
    OT_EXPECT(!portico_window_surface_geometry_can_crop(&want));
    g = portico_window_surface_geometry_crop(want, limit + 2, 1);
    OT_EXPECT(!portico_window_surface_geometry_cropped(&g));
    OT_EXPECT(g.content_w == limit + 2);
    want = portico_window_surface_geometry_for(1, limit + 1, 1.0f, true);
    OT_EXPECT(!portico_window_surface_geometry_can_crop(&want));
    /* A 32-bit multiplication would wrap the first dimension to 896. */
    want = portico_window_surface_geometry_for(1431656064, 1, 3.0f, false);
    OT_EXPECT(want.buffer_w == 1431656064 && want.buffer_scale == 1);
    OT_EXPECT(!portico_window_surface_geometry_can_crop(&want));
    want = portico_window_surface_geometry_for(1431656064, 1, 3.0f, true);
    OT_EXPECT(want.buffer_w == INT32_MAX && want.buffer_h == 3);
    OT_EXPECT(!portico_window_surface_geometry_can_crop(&want));
    want = (portico_window_surface_geometry){};
    OT_EXPECT(!portico_window_surface_geometry_can_crop(&want));
}

/* Exhaustive sweep: whatever the wanted size/scale and the extent actually
 * acquired, the reconciled geometry legally describes that extent. */
static void test_reconcile_is_always_legal(void) {
    static const float scales[] = {1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f};
    uint32_t checked = 0, illegal = 0;
    for (int fractional = 0; fractional < 2; fractional++)
        for (size_t si = 0; si < sizeof scales / sizeof scales[0]; si++)
            for (int32_t w = 1; w <= 37; w += 3)
                for (uint32_t ew = 1; ew <= 61; ew += 2)
                    for (uint32_t eh = 1; eh <= 61; eh += 5) {
                        const portico_window_surface_geometry want =
                            portico_window_surface_geometry_for(w, w + 1, scales[si], fractional);
                        const portico_window_surface_geometry g =
                            portico_window_surface_geometry_reconcile(want, ew, eh);
                        const portico_window_surface_geometry crop =
                            portico_window_surface_geometry_crop(want, ew, eh);
                        const bool fits = ew >= want.buffer_w && eh >= want.buffer_h;
                        checked++;
                        if (!portico_window_surface_geometry_describes(&g, ew, eh) ||
                            portico_window_surface_geometry_cropped(&g) ||
                            !portico_window_surface_geometry_describes(&crop, ew, eh) ||
                            (fits &&
                             (crop.content_w != want.buffer_w || crop.content_h != want.buffer_h ||
                              crop.logical_w != want.logical_w ||
                              crop.logical_h != want.logical_h)) ||
                            (!fits && !portico_window_surface_geometry_equal(&crop, &g)))
                            illegal++;
                    }
    OT_EXPECT(checked > 10000u);
    OT_EXPECT(illegal == 0u);
}

int main(void) {
    test_integer_scale_is_an_exact_multiple();
    test_fractional_scale_maps_through_viewport();
    test_degenerate_inputs_clamp();
    test_old_buffer_is_not_described_by_new_scale();
    test_reconcile_against_actual_extent();
    test_crop_retains_requested_pixels();
    test_crop_changes_without_changing_buffer_or_destination();
    test_crop_source_range();
    test_reconcile_is_always_legal();
    return OT_REPORT();
}
