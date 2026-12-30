#include <android_native_app_glue.h>
#include <stdint.h>

/* Entered once on native_app_glue's new pthread before user code runs. Own
 * this attachment and release its JNI locals before entering the window loop. */
const char *portico_android_dirs(struct android_app *app, uint16_t *cache, size_t *length) {
    ANativeActivity *activity = app->activity;
    JavaVM *vm = activity->vm;
    JNIEnv *env = nullptr;
    if ((*vm)->AttachCurrentThread(vm, &env, nullptr) != JNI_OK)
        return nullptr;

    const char *files = nullptr;
    jclass cls = (*env)->GetObjectClass(env, activity->clazz);
    jmethodID get_cache =
        cls ? (*env)->GetMethodID(env, cls, "getCacheDir", "()Ljava/io/File;") : nullptr;
    if (!get_cache)
        goto done;
    jobject dir = (*env)->CallObjectMethod(env, activity->clazz, get_cache);
    if ((*env)->ExceptionCheck(env) || !dir)
        goto done;
    jclass file = (*env)->GetObjectClass(env, dir);
    jmethodID absolute =
        file ? (*env)->GetMethodID(env, file, "getAbsolutePath", "()Ljava/lang/String;") : nullptr;
    if (!absolute)
        goto done;
    jstring path = (*env)->CallObjectMethod(env, dir, absolute);
    if ((*env)->ExceptionCheck(env) || !path)
        goto done;
    jsize count = (*env)->GetStringLength(env, path);
    if (count > 0 && (size_t)count <= *length) {
        (*env)->GetStringRegion(env, path, 0, count, cache);
        *length = (size_t)count;
        files = activity->internalDataPath;
    }
done:
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        files = nullptr;
    }
    (*vm)->DetachCurrentThread(vm);
    return files;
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
