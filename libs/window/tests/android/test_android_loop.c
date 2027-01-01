/* The NDK boundary is in-process. Run the real Android dispatcher, presenter,
 * event seam and frame pacer against scripted glue commands and vsync. */
#include "android/keyboard.h"
#include "optics_test.h"
#include <android/choreographer.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <portico/window/android.h>
#include <portico/window/state.h>

static struct {
    ALooper looper;
    AChoreographer clock;
    ANativeWindow window;
    int64_t now;
    void (*advance)(struct android_app *, unsigned);
    unsigned step, attaches, detaches, frames, pauses, resumes, finishes;
    bool attached, resumed, closed, held, close_on_attach, controller_held;
    portico_window_input last;
    portico_window_event_resize resized;
    const void *bytes;
    size_t length;
} state;

ALooper *ALooper_forThread(void) {
    return &state.looper;
}

static void process(struct android_app *app, struct android_poll_source *source) {
    OT_REQUIRE(state.step < 32);
    state.now += 10000000;
    state.advance(app, state.step++);
}

int ALooper_pollOnce(int timeout_ms, int *fd, int *events, void **data) {
    static struct android_poll_source source = {.process = process};
    if (!timeout_ms)
        return ALOOPER_POLL_TIMEOUT;
    *data = &source;
    return LOOPER_ID_MAIN;
}

int64_t portico_window_now_ns(void) {
    return state.now;
}

AChoreographer *AChoreographer_getInstance(void) {
    return &state.clock;
}

void AChoreographer_postFrameCallback64(AChoreographer *clock, void (*pulse)(int64_t, void *),
                                        void *user) {
    OT_REQUIRE(!clock->pulse);
    clock->pulse = pulse;
    clock->user = user;
}

static void vsync(void) {
    const AChoreographer clock = state.clock;
    OT_REQUIRE(clock.pulse);
    state.clock = (AChoreographer){};
    clock.pulse(state.now, clock.user);
}

static unsigned flag_changes;

void ANativeActivity_setWindowFlags(ANativeActivity *activity, uint32_t add, uint32_t remove) {
    OT_EXPECT(activity != nullptr);
    const bool enable = flag_changes % 2 == 0;
    OT_EXPECT(add == (enable ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0));
    OT_EXPECT(remove == (enable ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON));
    ++flag_changes;
}

void ANativeActivity_finish(ANativeActivity *activity) {
    ++state.finishes;
}

/* A stock host with no editor or accessibility bridge. */
static jint no_jni(JavaVM *vm, void **env, jint version) {
    return -1;
}

/* This fixture supplies only touch input. */
void portico_window_android_keyboard_reset(android_keyboard *keyboard) {}
bool portico_window_android_key(android_keyboard *keyboard, portico_window_accum *input,
                                ANativeActivity *activity, const AInputEvent *event) {
    OT_MANUAL_FAIL();
    return false;
}

static bool attach(void *user, const portico_window_surface *surface) {
    OT_EXPECT(!state.attached && state.resumed);
    OT_EXPECT(surface->kind == PORTICO_WINDOW_SURFACE_ANDROID && surface->window == &state.window);
    state.attached = true;
    ++state.attaches;
    if (state.close_on_attach)
        portico_window_close();
    return true;
}

static void detach(void *user) {
    OT_EXPECT(state.attached);
    state.attached = false;
    ++state.detaches;
}

static bool frame(void *user, const portico_window_surface *surface,
                  const portico_window_input *input) {
    OT_EXPECT(state.resumed && state.attached && !state.closed && !state.finishes);
    OT_EXPECT(surface->width == (uint32_t)state.window.width && surface->width > 0);
    OT_EXPECT(surface->height == (uint32_t)state.window.height && surface->height > 0);
    OT_EXPECT(input->display_size.x * surface->scale == surface->width);
    OT_EXPECT(input->display_size.y * surface->scale == surface->height);
    OT_EXPECT(state.resized.width == input->display_size.x);
    OT_EXPECT(state.resized.height == input->display_size.y);
    state.last = *input;
    ++state.frames;
    return true;
}

static portico_window_event_disposition event(portico_window_event *e, void *user) {
    OT_EXPECT(!state.closed);
    switch (e->type) {
    case PORTICO_WINDOW_EVENT_RESUMED:
        OT_EXPECT(!state.resumed && !state.finishes);
        state.resumed = true;
        ++state.resumes;
        break;
    case PORTICO_WINDOW_EVENT_PAUSED:
        OT_EXPECT(state.resumed && !state.held);
        state.resumed = false;
        ++state.pauses;
        break;
    case PORTICO_WINDOW_EVENT_RESIZE:
        state.resized = e->resize;
        break;
    case PORTICO_WINDOW_EVENT_TOUCH:
        OT_EXPECT(state.resumed);
        state.held = e->touch.phase == PORTICO_WINDOW_TOUCH_DOWN;
        break;
    case PORTICO_WINDOW_EVENT_CLOSE:
        OT_EXPECT(!state.resumed && !state.held);
        state.closed = true;
        break;
    default:
        break;
    }
    return PORTICO_WINDOW_EVENT_PASS;
}

static void cancel_controller(void *user) {
    OT_EXPECT(user == &state);
    state.controller_held = false;
}

static const void *save(size_t *length, void *user) {
    OT_EXPECT(user == &state);
    *length = state.length;
    return state.bytes;
}

static void save_and_check(struct android_app *app, const void *bytes, size_t size, bool accepted) {
    OT_REQUIRE(!app->savedState && !app->savedStateSize);
    state.bytes = bytes;
    state.length = size;
    app->onAppCmd(app, APP_CMD_SAVE_STATE);
    if (accepted) {
        OT_REQUIRE(app->savedState && app->savedState != bytes && app->savedStateSize == size);
        OT_EXPECT_MEM_EQ(app->savedState, bytes, size);
    } else {
        OT_EXPECT(!app->savedState && !app->savedStateSize);
    }
    free(app->savedState);
    app->savedState = nullptr;
    app->savedStateSize = 0;
}

static void destroy(struct android_app *app) {
    app->destroyRequested = 1;
    app->onAppCmd(app, APP_CMD_DESTROY);
}

static void lifecycle(struct android_app *app, unsigned step) {
    AInputEvent down = {.action = AMOTION_EVENT_ACTION_DOWN};
    switch (step) {
    case 0:
        app->inputQueue = &state;
        app->onAppCmd(app, APP_CMD_INPUT_CHANGED);
        app->onAppCmd(app, APP_CMD_RESUME);
        app->onAppCmd(app, APP_CMD_RESUME);
        app->onAppCmd(app, APP_CMD_GAINED_FOCUS);
        break;
    case 1:
        OT_EXPECT(state.resumes == 1 && !state.attaches && !state.frames);
        app->window = &state.window;
        app->onAppCmd(app, APP_CMD_INIT_WINDOW);
        break;
    case 2:
        OT_EXPECT(portico_window_android_set_keep_screen_on(true));
        OT_EXPECT(portico_window_android_set_keep_screen_on(true));
        OT_EXPECT(flag_changes == 1);
        OT_EXPECT(!portico_window_android_set_immersive(true)); /* no Java bridge */
        OT_EXPECT(state.frames == 1);
        OT_EXPECT(app->onInputEvent(app, &down) == 1);
        break;
    case 3:
        OT_EXPECT(state.frames == 1);
        vsync();
        break;
    case 4:
        OT_EXPECT(state.frames == 2 && state.last.mouse_pressed[0] && state.last.mouse_down[0]);
        OT_EXPECT_NEAR(state.last.dt_seconds, 0.020, 1e-6);
        app->onAppCmd(app, APP_CMD_PAUSE);
        OT_EXPECT(flag_changes == 2);
        OT_EXPECT(!portico_window_android_set_keep_screen_on(true));
        app->onAppCmd(app, APP_CMD_STOP);
        OT_EXPECT(app->onInputEvent(app, &down) == 0);
        vsync();
        break;
    case 5: {
        OT_EXPECT(state.frames == 2 && state.attached && state.pauses == 1);
        static const unsigned char bytes[PORTICO_WINDOW_ANDROID_MAX_STATE_SIZE + 1] = {1, 0, 2};
        save_and_check(app, bytes, 3, true);
        save_and_check(app, bytes, PORTICO_WINDOW_ANDROID_MAX_STATE_SIZE, true);
        save_and_check(app, bytes, sizeof bytes, false);
        save_and_check(app, bytes, 0, false);
        save_and_check(app, nullptr, 1, false);
        app->onAppCmd(app, APP_CMD_RESUME);
        break;
    }
    case 6:
        OT_EXPECT(portico_window_android_set_keep_screen_on(true));
        OT_EXPECT(portico_window_android_set_keep_screen_on(false));
        OT_EXPECT(portico_window_android_set_keep_screen_on(false));
        OT_EXPECT(flag_changes == 4);
        if (state.frames == 2)
            vsync();
        break;
    case 7:
        OT_EXPECT(state.frames == 3 && state.last.mouse_released[0]);
        OT_EXPECT(!state.last.mouse_down[0] && !state.last.mouse_pressed[0]);
        OT_EXPECT(state.last.cursor.x < 0 && state.last.dt_seconds == 0);
        state.window.width = 0;
        app->onAppCmd(app, APP_CMD_WINDOW_RESIZED);
        vsync();
        break;
    case 8:
        OT_EXPECT(state.frames == 3);
        state.window = (ANativeWindow){640, 480};
        app->config->density = 320;
        app->onAppCmd(app, APP_CMD_WINDOW_RESIZED);
        app->onAppCmd(app, APP_CMD_CONFIG_CHANGED);
        OT_EXPECT(app->onInputEvent(app, &down) == 1);
        break;
    case 9:
        vsync();
        break;
    case 10:
        OT_EXPECT(state.frames == 4 && state.attaches == 1 && !state.detaches);
        OT_EXPECT(state.last.display_size.x == 320 && state.last.display_size.y == 240);
        OT_EXPECT(state.last.cursor.x == 12 && state.last.cursor.y == 18);
        state.controller_held = true;
        app->onAppCmd(app, APP_CMD_LOST_FOCUS);
        OT_EXPECT(!state.controller_held && state.resumed);
        app->onAppCmd(app, APP_CMD_GAINED_FOCUS);
        OT_EXPECT(app->onInputEvent(app, &down) == 1);
        state.controller_held = true;
        app->inputQueue = nullptr;
        app->onAppCmd(app, APP_CMD_INPUT_CHANGED);
        OT_EXPECT(!state.held && !state.controller_held);
        state.controller_held = true;
        app->onAppCmd(app, APP_CMD_TERM_WINDOW);
        OT_EXPECT(!state.controller_held && !state.attached && state.resumed);
        app->window = nullptr;
        OT_EXPECT(!app->onInputEvent(app, &down));
        vsync();
        break;
    case 11:
        app->inputQueue = &state;
        app->onAppCmd(app, APP_CMD_INPUT_CHANGED);
        app->window = &state.window;
        app->onAppCmd(app, APP_CMD_INIT_WINDOW);
        break;
    case 12:
        OT_EXPECT(portico_window_android_set_keep_screen_on(true));
        OT_EXPECT(state.frames == 5 && state.attaches == 2 && state.detaches == 1);
        OT_EXPECT(app->onInputEvent(app, &down) == 1);
        destroy(app);
        break;
    }
}

static void close_during_startup(struct android_app *app, unsigned step) {
    if (!step) {
        app->window = &state.window;
        app->onAppCmd(app, APP_CMD_INIT_WINDOW);
        app->onAppCmd(app, APP_CMD_RESUME);
    } else {
        OT_EXPECT(state.finishes == 1 && state.frames == 0);
        app->onAppCmd(app, APP_CMD_PAUSE);
        app->onAppCmd(app, APP_CMD_RESUME);
        destroy(app);
    }
}

static void close_in_ui(void *user, const portico_window_input *in, portico_window_ui_frame *out) {
    portico_window_close();
}

static void run(void (*advance)(struct android_app *, unsigned), const portico_window_ui_host *ui) {
    memset(&state, 0, sizeof state);
    state.advance = advance;
    state.close_on_attach = advance == close_during_startup && !ui;
    state.window = (ANativeWindow){480, 640};
    AConfiguration config = {.density = 160};
    JavaVM vm = &(struct test_vm){.GetEnv = no_jni};
    ANativeActivity activity = {.vm = &vm};
    struct android_app app = {
        .looper = ALooper_forThread(), .config = &config, .activity = &activity};
    portico_window_android_bind(&(portico_window_android_opts){
        .app = &app, .save_state = save, .user = &state, .on_input_cancel = cancel_controller});
    const portico_window_opts host = {
        .attach = attach, .detach = detach, .frame = frame, .on_event = event, .ui = ui};
    OT_EXPECT(portico_window_run(&host) == 0);
    OT_EXPECT(!app.onInputEvent && !app.onAppCmd && state.closed);
    OT_EXPECT(state.pauses == state.resumes && state.detaches == state.attaches);
}

int main(void) {
    OT_EXPECT(!portico_window_android_set_keep_screen_on(true));
    run(lifecycle, nullptr);
    OT_EXPECT(flag_changes == 6);
    OT_EXPECT(state.resumes == 2 && state.attaches == 2);
    run(close_during_startup, nullptr);
    OT_EXPECT(state.resumes == 1 && state.attaches == 1);
    run(close_during_startup, &(portico_window_ui_host){.frame = close_in_ui});
    OT_EXPECT(state.resumes == 1 && state.attaches == 1);
    return OT_REPORT();
}
