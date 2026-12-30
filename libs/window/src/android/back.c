#include "android/back.h"
#include "android/jni_scope.h"
#include "android/services.h"
#include "platform_wakeup.h"

#include <portico/window/android.h>
#include <stdatomic.h>
#include <stdlib.h>

typedef struct android_back_bridge {
    ANativeActivity *activity;
    portico_window_accum *input;
    jmethodID update;
    jlong session;
    bool enabled, focused, pending_clear;
} android_back_bridge;

static thread_local android_back_bridge back;
static atomic_uint_fast64_t next_session = 1;

static void dispatch(void *arg) {
    const jlong session = *(jlong *)arg;
    free(arg);
    if (!back.enabled || !back.focused || session != back.session || !android_services_wake())
        return;
    portico_window_emit_key(back.input, PORTICO_WINDOW_KEY_ESCAPE, true, false);
    portico_window_emit_key(back.input, PORTICO_WINDOW_KEY_ESCAPE, false, false);
}

/* Java callbacks only carry the registration's cookie. A delayed gesture
 * must never reach a replacement activity or a newly opened screen. */
static void JNICALL enqueue(JNIEnv *env, jclass cls, jlong session) {
    (void)env;
    (void)cls;
    if (!session)
        return;
    jlong *copy = malloc(sizeof *copy);
    if (copy) {
        *copy = session;
        if (portico_window_platform_wakeup_post(dispatch, copy))
            free(copy);
    }
}

void android_back_init(ANativeActivity *activity, portico_window_accum *input) {
    android_jni_scope scope;
    JNIEnv *env = android_jni_open(activity, &scope);
    if (!env)
        return;
    jclass cls = (*env)->GetObjectClass(env, activity->clazz);
    jmethodID update = cls ? (*env)->GetMethodID(env, cls, "updateBack", "(J)V") : nullptr;
    const JNINativeMethod method =
        android_jni_method("nativeBack", "(J)V", (void (*)(void))enqueue);
    if (update && (*env)->RegisterNatives(env, cls, &method, 1) == JNI_OK)
        back = (android_back_bridge){.activity = activity, .input = input, .update = update};
    android_jni_close(&scope);
}

static bool synchronize(void) {
    const bool register_back = back.enabled && back.focused;
    if (!back.pending_clear && register_back == (back.session != 0))
        return true;
    if (!register_back) {
        /* Even a failed JNI post must invalidate the old callback. */
        back.session = 0;
        back.pending_clear = true;
    }
    android_jni_scope scope;
    JNIEnv *env = android_jni_open(back.activity, &scope);
    if (!env)
        return false;
    const jlong session = register_back ? (jlong)atomic_fetch_add(&next_session, 1) : 0;
    (*env)->CallVoidMethod(env, back.activity->clazz, back.update, session);
    const bool ok = !(*env)->ExceptionCheck(env);
    if (ok) {
        back.session = session;
        back.pending_clear = false;
    }
    android_jni_close(&scope);
    return ok;
}

bool portico_window_android_set_back_as_escape(bool enabled) {
    if (!back.update)
        return false;
    back.enabled = enabled;
    return synchronize();
}

void android_back_focus(bool focused) {
    back.focused = focused;
    (void)synchronize();
}

void android_back_shutdown(void) {
    android_back_focus(false);
    back = (android_back_bridge){};
}
