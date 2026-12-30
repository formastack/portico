#include "android/presenter.h"
#include "ui_host.h"

#include <android/log.h>
#include <errno.h>

static portico_window_result present(android_presenter *p, const portico_window_ticket *ticket,
                                     const portico_window_input *input) {
    const portico_window_result r = output_draw(p->opts, ticket, input, nullptr, nullptr);
    if (r == PORTICO_WINDOW_OK && !p->logged) {
        p->logged = true;
        atomic_store(&p->presented, true);
        __android_log_print(ANDROID_LOG_INFO, "Portico", "first present generation=%u",
                            p->generation);
    }
    return r;
}
static void *present_loop(void *arg) {
    android_presenter *p = arg;
    while (!atomic_load(&p->stopping)) {
        portico_window_result r = PORTICO_WINDOW_FAILED;
        if (sem_wait(&p->ready) == 0) {
            if (atomic_load(&p->stopping))
                break;
            /* A publish after this point must post again, even when it
             * races the claim. Older superseded packets need no wakeups. */
            atomic_store(&p->notified, false);
            const portico_window_ticket *pkt = output_claim(p->opts, nullptr);
            if (!pkt)
                continue;
            r = present(p, pkt, nullptr);
            if (r == PORTICO_WINDOW_RETRY) {
                /* No image was acquired. Ask for a fresh packet without
                 * throwing away the current swapchain or polling the GPU. */
                atomic_store(&p->retry, true);
                ALooper_wake(p->looper);
                continue;
            }
        } else if (errno == EINTR) {
            continue;
        }
        if (r != PORTICO_WINDOW_OK) {
            android_log_failure("present", r);
            atomic_store(&p->error, r);
            ALooper_wake(p->looper);
            break;
        }
    }
    return nullptr;
}

void android_presenter_start(android_presenter *p) {
    atomic_store(&p->error, PORTICO_WINDOW_OK);
    atomic_store(&p->retry, false);
    p->logged = false;
    atomic_store(&p->stopping, false);
    atomic_store(&p->notified, false);

    if (!output_threaded(p->opts))
        return;
    if (sem_init(&p->ready, 0, 0) != 0)
        return;
    p->threaded = pthread_create(&p->thread, nullptr, present_loop, p) == 0;
    if (!p->threaded)
        sem_destroy(&p->ready);
}

void android_presenter_stop(android_presenter *p) {
    if (p->threaded) {
        atomic_store(&p->stopping, true);
        sem_post(&p->ready);
        pthread_join(p->thread, nullptr);
        sem_destroy(&p->ready);
        p->threaded = false;
    }
}
portico_window_result android_presenter_publish(android_presenter *p,
                                                const portico_window_ticket *ticket,
                                                const portico_window_input *input) {
    if (!output_publish(p->opts, ticket))
        return PORTICO_WINDOW_FAILED;
    if (!p->threaded)
        return present(p, output_claim(p->opts, ticket), input);
    if (!atomic_exchange(&p->notified, true))
        sem_post(&p->ready);
    return PORTICO_WINDOW_OK;
}
