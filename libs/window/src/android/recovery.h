#ifndef PORTICO_WINDOW_ANDROID_RECOVERY_H
#define PORTICO_WINDOW_ANDROID_RECOVERY_H
#include <portico/window/presentation.h>

/* A replacement surface resolves stale swapchain and native-window errors.
 * A worker can still finish with a fatal error or device loss during join.
 * Neither may be cleared by a successful detach of the old target. */
[[nodiscard]] static inline portico_window_result
android_detach_result(portico_window_result worker, portico_window_result detach) {
    if (worker == PORTICO_WINDOW_FAILED || detach == PORTICO_WINDOW_FAILED)
        return PORTICO_WINDOW_FAILED;
    if (worker == PORTICO_WINDOW_DEVICE_LOST)
        return PORTICO_WINDOW_DEVICE_LOST;
    return detach;
}

/* Retry budgets have distinct lifetimes. Successful presentation resets
 * transient WSI failures. Only a new run can opt into another device start. */
typedef struct android_recovery {
    bool device_restart_available;
    bool native_replaced;
    unsigned stale_generations;
} android_recovery;

typedef enum android_recovery_action : uint32_t {
    ANDROID_RETRY_FRAME,
    ANDROID_REBUILD_SWAPCHAIN,
    ANDROID_REPLACE_SURFACE,
    ANDROID_RESTART_DEVICE,
    ANDROID_FAIL,
} android_recovery_action;

[[nodiscard]] static inline android_recovery_action android_recover(android_recovery *budget,
                                                                    portico_window_result error) {
    switch (error) {
    case PORTICO_WINDOW_RETRY:
        return ANDROID_RETRY_FRAME;
    case PORTICO_WINDOW_OUTDATED:
        /* Allow a short burst of conflicting transforms during rotation,
         * never an unlimited sequence of unpresentable generations. */
        if (budget->stale_generations >= 8)
            return ANDROID_FAIL;
        ++budget->stale_generations;
        return ANDROID_REBUILD_SWAPCHAIN;
    case PORTICO_WINDOW_SURFACE_LOST:
        if (budget->native_replaced)
            return ANDROID_FAIL;
        budget->native_replaced = true;
        return ANDROID_REPLACE_SURFACE;
    case PORTICO_WINDOW_DEVICE_LOST:
        if (!budget->device_restart_available)
            return ANDROID_FAIL;
        budget->device_restart_available = false;
        return ANDROID_RESTART_DEVICE;
    default:
        return ANDROID_FAIL;
    }
}

static inline void android_reset_wsi_budget(android_recovery *budget) {
    budget->native_replaced = false;
    budget->stale_generations = 0;
}
#endif
