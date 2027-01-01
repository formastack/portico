/* Host-side subset of the glue contract. Only the loop test includes this tree. */
#ifndef PORTICO_TEST_ANDROID_NATIVE_APP_GLUE_H
#define PORTICO_TEST_ANDROID_NATIVE_APP_GLUE_H

#include <android/looper.h>
#include <android/native_activity.h>
#include <pthread.h>

typedef struct ARect {
    int32_t left, top, right, bottom;
} ARect;

typedef struct ANativeWindow {
    int32_t width, height;
} ANativeWindow;

typedef struct AConfiguration {
    int32_t density;
} AConfiguration;

struct AInputEvent {
    int32_t action;
};

struct android_app {
    ANativeActivity *activity;
    ALooper *looper;
    void *inputQueue;
    ANativeWindow *window;
    AConfiguration *config;
    ARect contentRect;
    pthread_mutex_t mutex;
    int destroyRequested;
    void *savedState;
    size_t savedStateSize;
    void (*onAppCmd)(struct android_app *, int32_t);
    int32_t (*onInputEvent)(struct android_app *, AInputEvent *);
};

struct android_poll_source {
    void (*process)(struct android_app *, struct android_poll_source *);
};

enum : int {
    LOOPER_ID_MAIN = 1,
    LOOPER_ID_INPUT,
    APP_CMD_INPUT_CHANGED,
    APP_CMD_INIT_WINDOW,
    APP_CMD_TERM_WINDOW,
    APP_CMD_RESUME,
    APP_CMD_PAUSE,
    APP_CMD_STOP,
    APP_CMD_GAINED_FOCUS,
    APP_CMD_LOST_FOCUS,
    APP_CMD_CONFIG_CHANGED,
    APP_CMD_WINDOW_RESIZED,
    APP_CMD_CONTENT_RECT_CHANGED,
    APP_CMD_WINDOW_REDRAW_NEEDED,
    APP_CMD_LOW_MEMORY,
    APP_CMD_SAVE_STATE,
    APP_CMD_DESTROY,
    ACONFIGURATION_UI_MODE_NIGHT_YES,
    ACONFIGURATION_UI_MODE_NIGHT_NO,
    AINPUT_EVENT_TYPE_KEY,
    AINPUT_EVENT_TYPE_MOTION,
    AMOTION_EVENT_TOOL_TYPE_FINGER,
    AMOTION_EVENT_TOOL_TYPE_STYLUS,
    AMOTION_EVENT_TOOL_TYPE_ERASER,
    AMOTION_EVENT_TOOL_TYPE_MOUSE,
    AMOTION_EVENT_ACTION_HOVER_MOVE,
    AMOTION_EVENT_ACTION_HOVER_ENTER,
    AMOTION_EVENT_ACTION_HOVER_EXIT,
    AMOTION_EVENT_ACTION_DOWN,
    AMOTION_EVENT_ACTION_POINTER_DOWN,
    AMOTION_EVENT_ACTION_UP,
    AMOTION_EVENT_ACTION_POINTER_UP,
    AMOTION_EVENT_ACTION_MOVE,
    AMOTION_EVENT_ACTION_CANCEL,
    AMOTION_EVENT_ACTION_MASK = 0xff,
    AMOTION_EVENT_ACTION_POINTER_INDEX_MASK = 0xff00,
    AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT = 8,
    ACONFIGURATION_DENSITY_MEDIUM = 160,
    ACONFIGURATION_DENSITY_ANY = 0xfffe,
};

void ANativeActivity_setWindowFlags(ANativeActivity *activity, uint32_t add, uint32_t remove);
void ANativeActivity_finish(ANativeActivity *activity);
#define ANativeWindow_getWidth(window) ((window)->width)
#define ANativeWindow_getHeight(window) ((window)->height)
#define AConfiguration_getDensity(config) ((config)->density)
#define AConfiguration_getUiModeNight(config) ACONFIGURATION_UI_MODE_NIGHT_NO
#define AConfiguration_getLanguage(config, out) ((out)[0] = 0)
#define AConfiguration_getCountry(config, out) ((out)[0] = 0)
#define AInputEvent_getType(event) AINPUT_EVENT_TYPE_MOTION
#define AMotionEvent_getAction(event) ((event)->action)
#define AMotionEvent_getPointerCount(event) 1
#define AMotionEvent_getPointerId(event, index) 1
#define AMotionEvent_getToolType(event, index) AMOTION_EVENT_TOOL_TYPE_FINGER
#define AMotionEvent_getX(event, index) 24.0f
#define AMotionEvent_getY(event, index) 36.0f
#define AMotionEvent_getPressure(event, index) 1.0f

#endif
