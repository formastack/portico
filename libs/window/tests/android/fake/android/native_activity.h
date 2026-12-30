#ifndef PORTICO_TEST_ANDROID_NATIVE_ACTIVITY_H
#define PORTICO_TEST_ANDROID_NATIVE_ACTIVITY_H

#include <jni.h>

typedef struct AInputEvent AInputEvent;
typedef struct ANativeActivity {
    JavaVM *vm;
    jobject clazz;
    const char *internalDataPath;
} ANativeActivity;
#endif
