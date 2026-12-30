#include "dirs.h"
#include <android_native_app_glue.h>
#include <stdint.h>

void *portico_android_java_vm(struct android_app *app) {
    return app->activity->vm;
}

/* The glue releases this storage on resume or before a new save. */
const void *portico_android_restored_state(struct android_app *app, size_t *length) {
    *length = app->savedStateSize;
    return app->savedState;
}

const char *portico_android_dirs(struct android_app *app, uint16_t *cache, size_t *length) {
    return android_private_dirs(app->activity, cache, length);
}

/* A failure before window_run still has to acknowledge the framework's
 * synchronous glue commands, or the Java thread will wait forever. */
void portico_android_finish(struct android_app *app) {
    if (app->destroyRequested)
        return;
    ANativeActivity_finish(app->activity);
    while (!app->destroyRequested) {
        void *data = nullptr;
        int id = ALooper_pollOnce(-1, nullptr, nullptr, &data);
        if (id == LOOPER_ID_MAIN || id == LOOPER_ID_INPUT) {
            struct android_poll_source *source = data;
            source->process(app, source);
        }
    }
}
