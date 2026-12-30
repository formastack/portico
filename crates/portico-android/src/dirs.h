#ifndef PORTICO_ANDROID_DIRS_H
#define PORTICO_ANDROID_DIRS_H

#include "../../../libs/android_jni.h"
#include <android/native_activity.h>
#include <stddef.h>
#include <stdint.h>

/* The Activity owns the files path. On success *length changes from the
 * cache buffer's capacity to the exact UTF-16 length (no terminator). */
[[nodiscard]] static inline const char *android_private_dirs(ANativeActivity *activity,
                                                             uint16_t *cache, size_t *length) {
    if (!activity->internalDataPath || !*activity->internalDataPath)
        return nullptr;
    android_jni_scope scope;
    JNIEnv *env = android_jni_open_vm(activity->vm, &scope);
    if (!env)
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
        if (!(*env)->ExceptionCheck(env)) {
            *length = (size_t)count;
            files = activity->internalDataPath;
        }
    }
done:
    android_jni_close(&scope);
    return files;
}

#endif /* PORTICO_ANDROID_DIRS_H */
