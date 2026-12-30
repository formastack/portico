/* UI context allocations use the device allocator and accounting. */
#ifndef PORTICO_UI_CONTEXT_ALLOC_H
#define PORTICO_UI_CONTEXT_ALLOC_H

#include <optics/gfx/core.h>

[[nodiscard]] static inline void *portico_ui__context_alloc(optics_gfx_device *device, size_t bytes,
                                                            const char *kind) {
    const optics_gfx_device_alloc_opts opts = {
        .type = OPTICS_GFX_TYPE_DEVICE_ALLOC_OPTS,
        .bytes = bytes,
        .owner = "ui/core",
        .kind = kind,
        .scope = OPTICS_GFX_SCOPE_CONTEXT,
    };
    void *ptr = nullptr;
    return optics_gfx_device_alloc(device, &opts, &ptr) == OPTICS_GFX_OK ? ptr : nullptr;
}

static inline void portico_ui__context_free(optics_gfx_device *device, void *ptr,
                                            const char *kind) {
    const optics_gfx_device_free_opts opts = {
        .type = OPTICS_GFX_TYPE_DEVICE_FREE_OPTS,
        .ptr = ptr,
        .owner = "ui/core",
        .kind = kind,
        .scope = OPTICS_GFX_SCOPE_CONTEXT,
    };
    optics_gfx_device_free(device, &opts);
}

#endif
