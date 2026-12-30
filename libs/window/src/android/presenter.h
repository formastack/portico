#ifndef PORTICO_WINDOW_ANDROID_PRESENTER_H
#define PORTICO_WINDOW_ANDROID_PRESENTER_H

#include "frame/output.h"

#include <android/looper.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>

/* One worker per live NativeWindow. Surface mutation and packet teardown
 * only happen after join, including on an out-of-date swapchain. */
typedef struct android_presenter {
    const portico_window_opts *opts;
    ALooper *looper;
    bool attached;
    portico_window_buffer_info buffer;
    portico_window_surface native;
    bool logged;
    uint32_t generation;

    atomic_bool retry, presented;

    pthread_t thread;
    sem_t ready;
    bool threaded;
    atomic_bool stopping, notified;
    _Atomic(portico_window_result) error;

} android_presenter;

void android_presenter_start(android_presenter *p);
void android_presenter_stop(android_presenter *p);
[[nodiscard]] portico_window_result android_presenter_publish(android_presenter *p,
                                                              const portico_window_ticket *ticket,
                                                              const portico_window_input *input);
void android_log_failure(const char *stage, portico_window_result result);

#endif
