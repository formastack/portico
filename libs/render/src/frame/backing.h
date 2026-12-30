/* The render worker owns allocation policy. A ticket only grants permission
 * to crop. The window host always receives the actual committed extent. */
#ifndef PORTICO_RENDER_BACKING_H
#define PORTICO_RENDER_BACKING_H

#include <optics/gfx/core.h>
#include <portico/window/presentation.h>

typedef struct portico_render_extent {
    uint32_t width, height;
} portico_render_extent;

/* Keep the two most recent distinct requests accepted by this surface.
 * Repeated animation frames must not erase the direction of a drag. */
typedef struct portico_render_backing {
    portico_render_extent previous, current;
} portico_render_backing;

static inline void portico_render_backing_record(portico_render_backing *backing,
                                                 const portico_window_ticket *ticket) {
    if (!ticket->crop_to_surface) {
        *backing = (portico_render_backing){};
        return;
    }
    const portico_render_extent next = {ticket->surface.width, ticket->surface.height};
    if (next.width != backing->current.width || next.height != backing->current.height) {
        backing->previous = backing->current;
        backing->current = next;
    }
}

[[nodiscard]] static inline uint32_t portico_render_spare(uint32_t pixels) {
    constexpr uint32_t max_spare = 128;
    return pixels / 6 < max_spare ? pixels / 6 : max_spare;
}

[[nodiscard]] static inline bool portico_render_backing_fits(uint32_t capacity, uint32_t size) {
    return capacity >= size && capacity - size <= portico_render_spare(size);
}

/* Resizing reallocates both axes. Once the drag has a direction, plan both
 * axes together so exhausting the other axis a step later costs no rebuild.
 * Bound growth by the previous size's allowance so one step back still fits.
 * On a reversal or an isolated change, avoid speculative growth. */
[[nodiscard]] static inline uint32_t portico_render_backing_axis(uint32_t capacity, uint32_t size,
                                                                 uint32_t last, uint32_t prior) {
    if (prior && prior < last && last < size) {
        const uint32_t spare = portico_render_spare(last);
        if (last <= UINT32_MAX - spare && last + spare > size)
            return last + spare;
    }
    if (prior > last && last > size)
        return size;
    return portico_render_backing_fits(capacity, size) ? capacity : size;
}

[[nodiscard]] static inline portico_render_extent
portico_render_backing_target(const portico_window_ticket *ticket,
                              const optics_gfx_surface_info *info,
                              const portico_render_backing *backing) {
    const uint32_t w = ticket->surface.width, h = ticket->surface.height;
    if (!ticket->crop_to_surface)
        return (portico_render_extent){w, h};
    const portico_render_extent last = backing->current, prior = backing->previous;
    /* An exact request can itself be capped by the driver. Retry only after
     * the request changes or the surface becomes stale. */
    if (last.width == w && last.height == h && (info->width < w || info->height < h))
        return (portico_render_extent){info->width, info->height};

    /* A fractional viewport can resample a rounded axis. Changing its
     * texture length can change the filter weights even inside the crop.
     * Keep that axis exact and allow spare space on pixel-aligned axes. */
    const bool exact_w =
        ticket->fractional_viewport && (float)ticket->width * ticket->surface.scale != (float)w;
    const bool exact_h =
        ticket->fractional_viewport && (float)ticket->height * ticket->surface.scale != (float)h;
    if ((exact_w ? info->width == w : portico_render_backing_fits(info->width, w)) &&
        (exact_h ? info->height == h : portico_render_backing_fits(info->height, h)))
        return (portico_render_extent){info->width, info->height};
    return (portico_render_extent){
        exact_w ? w : portico_render_backing_axis(info->width, w, last.width, prior.width),
        exact_h ? h : portico_render_backing_axis(info->height, h, last.height, prior.height)};
}

/* Only a speculative allocation may be retried. If one axis is capped below
 * the visible region, padding on the other axis would leak into the fallback
 * mapping. Request the exact extent once, even if it too must be capped. */
[[nodiscard]] static inline optics_gfx_result
portico_render_backing_resize(optics_gfx_surface *surface, portico_render_extent target,
                              const portico_window_surface *window, optics_gfx_surface_info *info) {
    optics_gfx_result r = optics_gfx_surface_resize(surface, target.width, target.height);
    if (r == OPTICS_GFX_OK)
        optics_gfx_surface_get_info(surface, info);
    const bool spare = target.width != window->width || target.height != window->height;
    const bool short_axis =
        r == OPTICS_GFX_OK && (info->width < window->width || info->height < window->height);
    if (spare &&
        (short_axis || r == OPTICS_GFX_ERROR_OUT_OF_MEMORY || r == OPTICS_GFX_ERROR_OUT_OF_RANGE)) {
        r = optics_gfx_surface_resize(surface, window->width, window->height);
        if (r == OPTICS_GFX_OK)
            optics_gfx_surface_get_info(surface, info);
    }
    return r;
}

#endif
