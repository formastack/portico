/* platform_wakeup.c — shared queue behind the backend wakeup seam.
 *
 * See platform_wakeup.h for the contract. This file is deliberately
 * tiny: a lock-protected FIFO of (fn, user) pairs plus the registered
 * kick. The lock is a portable shim in the optics_gfx_platform_mutex style
 * (libs/gfx/src/core/platform.h): SRWLOCK on Windows, pthread_mutex
 * elsewhere — only the three-function contract in the header matters
 * to the rest of window.
 */

#include "platform_wakeup.h"

#include <stdbool.h>
#include <stdlib.h>

#if defined(_WIN32)
/* Keep the windows.h surface minimal, mirroring gfx's platform.h. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

typedef SRWLOCK portico_window_wakeup_mutex;
#define PORTICO_WINDOW_WAKEUP_MUTEX_INIT SRWLOCK_INIT
static inline void portico_window_wakeup_lock(portico_window_wakeup_mutex *m) {
    AcquireSRWLockExclusive(m);
}
static inline void portico_window_wakeup_unlock(portico_window_wakeup_mutex *m) {
    ReleaseSRWLockExclusive(m);
}
#else
#include <pthread.h>

typedef pthread_mutex_t portico_window_wakeup_mutex;
#define PORTICO_WINDOW_WAKEUP_MUTEX_INIT PTHREAD_MUTEX_INITIALIZER
static inline void portico_window_wakeup_lock(portico_window_wakeup_mutex *m) {
    pthread_mutex_lock(m);
}
static inline void portico_window_wakeup_unlock(portico_window_wakeup_mutex *m) {
    pthread_mutex_unlock(m);
}
#endif

typedef struct portico_window_wakeup_job {
    portico_window_wakeup_fn fn;
    void *user;
    struct portico_window_wakeup_job *next;
} portico_window_wakeup_job;

static portico_window_wakeup_mutex g_lock = PORTICO_WINDOW_WAKEUP_MUTEX_INIT;
static portico_window_wakeup_kick_fn g_kick = nullptr;
static void *g_kick_user = nullptr;
static portico_window_wakeup_job *g_head = nullptr;
static portico_window_wakeup_job *g_tail = nullptr;

void portico_window_platform_wakeup_set_kick(portico_window_wakeup_kick_fn kick, void *user) {
    portico_window_wakeup_lock(&g_lock);
    g_kick = kick;
    g_kick_user = user;
    portico_window_wakeup_unlock(&g_lock);
}

int portico_window_platform_wakeup_post(portico_window_wakeup_fn fn, void *user) {
    if (!fn)
        return -1;

    portico_window_wakeup_job *job = malloc(sizeof *job);
    if (!job)
        return -1;
    job->fn = fn;
    job->user = user;
    job->next = nullptr;

    portico_window_wakeup_kick_fn kick;
    void *kick_user;
    portico_window_wakeup_lock(&g_lock);
    if (!g_kick) {
        /* No loop registered: drop the callback (documented semantics). */
        portico_window_wakeup_unlock(&g_lock);
        free(job);
        return -1;
    }
    if (g_tail)
        g_tail->next = job;
    else
        g_head = job;
    g_tail = job;
    kick = g_kick;
    kick_user = g_kick_user;
    portico_window_wakeup_unlock(&g_lock);

    /* Kick outside the lock: the kick must not block, and this ordering
     * guarantees the job is visible to any drain that the kick provokes. */
    kick(kick_user);
    return 0;
}

void portico_window_platform_wakeup_drain(void) {
    for (;;) {
        portico_window_wakeup_lock(&g_lock);
        portico_window_wakeup_job *job = g_head;
        if (job) {
            g_head = job->next;
            if (!g_head)
                g_tail = nullptr;
        }
        portico_window_wakeup_unlock(&g_lock);

        if (!job)
            return;
        /* Run outside the lock so a callback may re-post without
         * deadlocking; such a job is picked up by the next iteration. */
        job->fn(job->user);
        free(job);
    }
}
