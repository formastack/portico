#ifndef PORTICO_WINDOW_ANDROID_JNI_SCOPE_H
#define PORTICO_WINDOW_ANDROID_JNI_SCOPE_H

#include "../../../android_jni.h"
#include <android/native_activity.h>
#include <string.h>

/* JNI stores function addresses in an object-pointer slot. Copy the address
 * representation explicitly so strict C builds avoid a function/object cast. */
static inline JNINativeMethod android_jni_method(const char *name, const char *signature,
                                                 void (*entry)(void)) {
    JNINativeMethod method = {.name = name, .signature = signature};
    static_assert(sizeof entry == sizeof method.fnPtr, "JNI native method address width");
    memcpy(&method.fnPtr, &entry, sizeof entry);
    return method;
}

[[nodiscard]] static inline JNIEnv *android_jni_open(ANativeActivity *activity,
                                                     android_jni_scope *scope) {
    return android_jni_open_vm(activity->vm, scope);
}

#endif /* PORTICO_WINDOW_ANDROID_JNI_SCOPE_H */
