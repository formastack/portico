/* Discovery is independent of button traffic. A controller can disconnect
 * without sending a final release event and can remain idle after connecting. */
#include "../../android_jni.h"
#include "android_devices.h"

#include <android/input.h>
#include <time.h>

static bool controller(int32_t sources) {
    return (sources & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD ||
           (sources & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK;
}

static bool enumerate(portico_gamepad_manager *manager, JNIEnv *env) {
    jclass input = (*env)->FindClass(env, "android/view/InputDevice");
    if (!input)
        return false;
    jmethodID ids = (*env)->GetStaticMethodID(env, input, "getDeviceIds", "()[I");
    if (!ids)
        return false;
    jmethodID device =
        (*env)->GetStaticMethodID(env, input, "getDevice", "(I)Landroid/view/InputDevice;");
    if (!device)
        return false;
    jmethodID sources = (*env)->GetMethodID(env, input, "getSources", "()I");
    if (!sources)
        return false;
    jintArray devices = (*env)->CallStaticObjectMethod(env, input, ids);
    if ((*env)->ExceptionCheck(env) || !devices)
        return false;
    jsize count = (*env)->GetArrayLength(env, devices);
    android_devices scan = {};
    for (jsize i = 0; i < count; ++i) {
        jint id;
        (*env)->GetIntArrayRegion(env, devices, i, 1, &id);
        if ((*env)->ExceptionCheck(env))
            return false;
        jobject pad = (*env)->CallStaticObjectMethod(env, input, device, id);
        if ((*env)->ExceptionCheck(env))
            return false;
        if (!pad)
            continue;
        jint mask = (*env)->CallIntMethod(env, pad, sources);
        (*env)->DeleteLocalRef(env, pad);
        if ((*env)->ExceptionCheck(env))
            return false;
        if (controller(mask))
            android_devices_observe(&scan, manager, id);
    }
    android_devices_apply(&scan, manager);
    return true;
}

void pad_backend_poll(portico_gamepad_manager *manager) {
    struct timespec now = {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    uint64_t ms = (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
    if (ms < manager->next_scan_ms)
        return;
    manager->next_scan_ms = ms + 500;
    android_jni_scope scope;
    JNIEnv *env = android_jni_open_vm(manager->vm, &scope);
    if (!env)
        return;
    /* A transient JNI failure leaves all live connections intact. */
    (void)enumerate(manager, env);
    android_jni_close(&scope);
}

void portico_gamepad_android_cancel(portico_gamepad_manager *manager) {
    android_devices_cancel(manager);
}

bool pad_backend_rumble(pad_slot *slot, float low, float high, uint32_t duration_ms) {
    (void)slot;
    (void)low;
    (void)high;
    (void)duration_ms;
    return false;
}

void pad_backend_close(portico_gamepad_manager *manager) {
    (void)manager;
}

static uint32_t button(int32_t code) {
    switch (code) {
    case AKEYCODE_BUTTON_A:
        return PORTICO_GAMEPAD_SOUTH;
    case AKEYCODE_BUTTON_B:
        return PORTICO_GAMEPAD_EAST;
    case AKEYCODE_BUTTON_X:
        return PORTICO_GAMEPAD_WEST;
    case AKEYCODE_BUTTON_Y:
        return PORTICO_GAMEPAD_NORTH;
    case AKEYCODE_BUTTON_L1:
        return PORTICO_GAMEPAD_LEFT_SHOULDER;
    case AKEYCODE_BUTTON_R1:
        return PORTICO_GAMEPAD_RIGHT_SHOULDER;
    case AKEYCODE_BUTTON_THUMBL:
        return PORTICO_GAMEPAD_LEFT_STICK;
    case AKEYCODE_BUTTON_THUMBR:
        return PORTICO_GAMEPAD_RIGHT_STICK;
    case AKEYCODE_BUTTON_SELECT:
        return PORTICO_GAMEPAD_SELECT;
    case AKEYCODE_BUTTON_START:
        return PORTICO_GAMEPAD_START;
    case AKEYCODE_BUTTON_MODE:
        return PORTICO_GAMEPAD_GUIDE;
    case AKEYCODE_DPAD_LEFT:
        return PORTICO_GAMEPAD_LEFT;
    case AKEYCODE_DPAD_RIGHT:
        return PORTICO_GAMEPAD_RIGHT;
    case AKEYCODE_DPAD_UP:
        return PORTICO_GAMEPAD_UP;
    case AKEYCODE_DPAD_DOWN:
        return PORTICO_GAMEPAD_DOWN;
    default:
        return 0;
    }
}

static float axis(const AInputEvent *event, int32_t code) {
    float v = AMotionEvent_getAxisValue(event, code, 0);
    if (v > 1)
        return 1;
    if (v < -1)
        return -1;
    return v == v ? v : 0;
}

static float trigger(const AInputEvent *event, int32_t axis1, int32_t axis2) {
    float first = axis(event, axis1), second = axis(event, axis2);
    float high = first > second ? first : second;
    return high > 0 ? high : 0;
}

bool portico_gamepad_android_input(portico_gamepad_manager *manager, const AInputEvent *event) {
    if (!manager || !event)
        return false;
    int32_t source = AInputEvent_getSource(event);
    int32_t id = AInputEvent_getDeviceId(event);
    if (!controller(source) &&
        !((source & AINPUT_SOURCE_DPAD) == AINPUT_SOURCE_DPAD && pad_find(manager, id)))
        return false;
    int32_t type = AInputEvent_getType(event);
    if (type == AINPUT_EVENT_TYPE_KEY) {
        int32_t code = AKeyEvent_getKeyCode(event);
        int32_t action = AKeyEvent_getAction(event);
        uint32_t bit = button(code);
        if ((!bit && code != AKEYCODE_BUTTON_L2 && code != AKEYCODE_BUTTON_R2) ||
            (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP))
            return false;
        pad_slot *slot = pad_connect(manager, id);
        if (!slot)
            return false;
        bool down = action == AKEY_EVENT_ACTION_DOWN;
        if (bit) {
            pad_set(slot, bit, down);
        } else if (code == AKEYCODE_BUTTON_L2) {
            slot->digital_left = down;
            if (!slot->analog_left)
                slot->state.left_trigger = down ? 1 : 0;
        } else {
            slot->digital_right = down;
            if (!slot->analog_right)
                slot->state.right_trigger = down ? 1 : 0;
        }
        return true;
    }
    if (type != AINPUT_EVENT_TYPE_MOTION)
        return false;
    int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
    if (action != AMOTION_EVENT_ACTION_CANCEL &&
        (action != AMOTION_EVENT_ACTION_MOVE || !AMotionEvent_getPointerCount(event)))
        return false;
    pad_slot *slot = pad_connect(manager, id);
    if (!slot)
        return false;
    portico_gamepad_state *state = &slot->state;
    if (action == AMOTION_EVENT_ACTION_CANCEL) {
        android_device_cancel(slot);
        return true;
    }
    state->left_x = axis(event, AMOTION_EVENT_AXIS_X);
    state->left_y = -axis(event, AMOTION_EVENT_AXIS_Y);
    state->right_x = axis(event, AMOTION_EVENT_AXIS_Z);
    state->right_y = -axis(event, AMOTION_EVENT_AXIS_RZ);
    state->left_trigger = trigger(event, AMOTION_EVENT_AXIS_LTRIGGER, AMOTION_EVENT_AXIS_BRAKE);
    state->right_trigger = trigger(event, AMOTION_EVENT_AXIS_RTRIGGER, AMOTION_EVENT_AXIS_GAS);
    slot->analog_left |= state->left_trigger > 0;
    slot->analog_right |= state->right_trigger > 0;
    if (!slot->analog_left && slot->digital_left)
        state->left_trigger = 1;
    if (!slot->analog_right && slot->digital_right)
        state->right_trigger = 1;
    pad_hat(slot, true, axis(event, AMOTION_EVENT_AXIS_HAT_X));
    pad_hat(slot, false, axis(event, AMOTION_EVENT_AXIS_HAT_Y));
    return true;
}
