/* Cocoa presentation worker. */
#include "cocoa/internal.h"

void *cocoa_presenter_thread_main(void *arg) {
    cocoa_present_context *ctx = (cocoa_present_context *)arg;
    PorticoWindowPlatform *pl = ctx->pl;

    (void)pthread_setname_np("window-presenter");

    while (atomic_load_explicit(&pl->presenter_running, memory_order_acquire)) {
        (void)dispatch_semaphore_wait(pl->present_sem, DISPATCH_TIME_FOREVER);
        if (!atomic_load_explicit(&pl->presenter_running, memory_order_acquire))
            break;
        @autoreleasepool {
            const portico_window_ticket *ticket = output_claim(ctx->cfg, nullptr);
            if (!ticket)
                continue;
            const portico_window_result result =
                output_draw(ctx->cfg, ticket, nullptr, nullptr, nullptr);
            if (result == PORTICO_WINDOW_OK) {
                continue;
            }
            atomic_store_explicit(&pl->presenter_result, result, memory_order_release);
            cocoa_wakeup_kick(nullptr);
            if (result != PORTICO_WINDOW_RETRY && result != PORTICO_WINDOW_OUTDATED)
                break;
        }
    }
    return nullptr;
}
