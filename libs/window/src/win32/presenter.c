/* Win32 presentation worker and DWM synchronisation. */
#include "win32/internal.h"

DWORD WINAPI win32_presenter_thread_main(LPVOID arg) {
    w32_present_context *ctx = (w32_present_context *)arg;
    w32_platform *pl = ctx->pl;

    /* Elevate presentation worker thread priority so display pacing
     * is not starved by background compilation or user-space compute tasks. */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    while (atomic_load_explicit(&pl->presenter_running, memory_order_acquire)) {
        (void)WaitForSingleObject(pl->present_event, INFINITE);
        if (!atomic_load_explicit(&pl->presenter_running, memory_order_acquire))
            break;
        const portico_window_ticket *ticket = output_claim(ctx->cfg, nullptr);
        if (!ticket)
            continue;
        const portico_window_result result =
            output_draw(ctx->cfg, ticket, nullptr, nullptr, nullptr);
        if (result == PORTICO_WINDOW_OK) {
            (void)DwmFlush();
            continue;
        }
        atomic_store_explicit(&pl->presenter_result, result, memory_order_release);
        w32_wakeup_kick(pl);
        if (result != PORTICO_WINDOW_RETRY && result != PORTICO_WINDOW_OUTDATED)
            break;
    }
    return 0;
}
