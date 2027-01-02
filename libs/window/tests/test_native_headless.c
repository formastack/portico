#include "optics_test.h"
#include <portico/window.h>
#include <pthread.h>
#include <string.h>

typedef struct fixture {
    unsigned starts, stops, frames, posts;
    bool accept;
} fixture;
static portico_window_event_disposition on_event(portico_window_event *ev, void *user) {
    (void)user;
    if (ev->type == PORTICO_WINDOW_EVENT_RESUMED || ev->type == PORTICO_WINDOW_EVENT_PAUSED ||
        ev->type == PORTICO_WINDOW_EVENT_RESIZE) {
        OT_EXPECT(ev->flags & PORTICO_WINDOW_EVENT_F_UNDROPPABLE);
        *ev = (portico_window_event){.type = PORTICO_WINDOW_EVENT_CLOSE};
        return PORTICO_WINDOW_EVENT_DROP;
    }
    return PORTICO_WINDOW_EVENT_PASS;
}
static void posted(void *user) {
    ++((fixture *)user)->posts;
}
static void teardown_job(void *user) {
    fixture *f = user;
    OT_EXPECT(f->stops == 0);
    OT_EXPECT(portico_window_post_to_main_thread(posted, f) == -1);
    ++f->posts;
}
static void *foreign_post(void *user) {
    fixture *f = user;
    f->accept = portico_window_post_to_main_thread(posted, f) == 0;
    return nullptr;
}
static void check_foreign_posts(void) {
    fixture f = {};
    portico_window_headless *a = nullptr, *b = nullptr;
    const portico_window_headless_desc opts = {};
    pthread_t worker;
    OT_REQUIRE(portico_window_headless_create(&opts, &a));
    OT_REQUIRE(portico_window_headless_create(&opts, &b));
    OT_REQUIRE(pthread_create(&worker, nullptr, foreign_post, &f) == 0);
    OT_REQUIRE(pthread_join(worker, nullptr) == 0);
    OT_EXPECT(!f.accept);
    OT_REQUIRE(portico_window_headless_step(a, 0));
    OT_REQUIRE(portico_window_headless_step(b, 0));
    OT_EXPECT(!f.posts);
    portico_window_headless_destroy(b);
    OT_REQUIRE(pthread_create(&worker, nullptr, foreign_post, &f) == 0);
    OT_REQUIRE(pthread_join(worker, nullptr) == 0);
    OT_EXPECT(f.accept);
    portico_window_headless_destroy(a);
    OT_EXPECT(f.posts == 1);
}
static bool start(void *user, const portico_window_headless_frame *frame,
                  const portico_window_ui_services *services) {
    fixture *f = user;
    f->starts++;
    OT_EXPECT(frame->width == 160 && frame->height == 120);
    OT_EXPECT(services->clipboard_set_text && services->clipboard_request_text);
    OT_EXPECT(portico_window_post_to_main_thread(posted, f) == 0);
    return f->accept;
}
static void stop(void *user) {
    fixture *f = user;
    OT_EXPECT(f->posts == 3);
    OT_EXPECT(portico_window_post_to_main_thread(posted, f) == -1);
    ++f->stops;
}
static bool frame(void *user, const portico_window_headless_frame *frame) {
    fixture *f = user;
    const portico_window_input *input = frame->input;
    OT_EXPECT(f->posts == 2);
    OT_EXPECT(portico_window_input_key_down(input, 'A'));
    if (!f->frames) {
        OT_EXPECT(frame->full_damage && input->key_count == 1 && input->keys[0].pressed);
        OT_EXPECT(frame->width == 160 && frame->height == 120);
    } else {
        OT_EXPECT(input->key_count == 0);
        OT_EXPECT(frame->full_damage && frame->width == 400 && frame->height == 200);
        OT_EXPECT(input->display_size.x == 200 && input->display_size.y == 100);
        portico_window_close();
    }
    f->frames++;
    return true;
}

typedef struct input_fixture {
    portico_window_ui_services services;
    unsigned frames, pastes, drops;
    bool building;
} input_fixture;

static bool input_start(void *user, const portico_window_headless_frame *frame,
                        const portico_window_ui_services *services) {
    ((input_fixture *)user)->services = *services;
    return true;
}

static void paste(void *user, const char *text, size_t len) {
    input_fixture *f = user;
    OT_EXPECT(!f->building && len == 3 && memcmp(text, "old", 3) == 0);
    ++f->pastes;
}

static void drop(void *user, const char *text, size_t len, portico_window_point pos) {
    int32_t width = 0;
    OT_EXPECT(portico_window_get_geometry(&width, nullptr) && width == 77);
    ++((input_fixture *)user)->drops;
}

static void focus(void *user, portico_window_node_id id) {
    int32_t width = 0;
    OT_EXPECT(portico_window_get_geometry(&width, nullptr) && width == 77);
    portico_window_close();
}

static portico_window_event_disposition edit_touch(portico_window_event *ev, void *user) {
    if (ev->type == PORTICO_WINDOW_EVENT_TOUCH) {
        if (ev->touch.phase == PORTICO_WINDOW_TOUCH_UP)
            return PORTICO_WINDOW_EVENT_DROP;
        ev->touch.phase = PORTICO_WINDOW_TOUCH_CANCEL;
        ev->touch.x = 42;
    }
    return PORTICO_WINDOW_EVENT_PASS;
}

static void build(void *user, const portico_window_input *in, portico_window_ui_frame *out) {
    input_fixture *f = user;
    f->building = true;
    if (f->frames == 0) {
        OT_EXPECT(in->mouse_pressed[0] && in->mouse_down[0] && in->cursor.x == 42);
        OT_EXPECT(in->preedit_cursor == 3 && !in->preedit_sel_lo && in->preedit_sel_hi == 3);
        portico_window_ui_services *s = &f->services;
        s->clipboard_set_text("old", 3, s->user);
        s->clipboard_request_text(s->user);
        s->clipboard_set_text("new", 3, s->user);
        OT_EXPECT(!f->pastes);
    } else if (f->frames == 1) {
        OT_EXPECT(!in->mouse_pressed[0] && !in->mouse_down[0] && in->mouse_released[0]);
        OT_EXPECT(in->cursor.x < 0 && f->pastes == 1);
    } else {
        out->clear_color = 0xff112233;
        if (f->frames <= 3) {
            portico_window_set_frame_policy(PORTICO_WINDOW_FRAME_STATIC);
        } else if (f->frames == 4) {
            portico_window_request_animation_frame();
            portico_window_set_frame_policy(PORTICO_WINDOW_FRAME_SKIP);
        } else if (f->frames == 6) {
            portico_window_set_frame_policy(PORTICO_WINDOW_FRAME_SKIP);
            portico_window_set_frame_policy(PORTICO_WINDOW_FRAME_STATIC);
            portico_window_request_animation_frame();
        }
    }
    ++f->frames;
    f->building = false;
}

static void check_input(void) {
    input_fixture f = {};
    const portico_window_ui_host ui = {
        .user = &f, .frame = build, .paste = paste, .drop = drop, .a11y_focus = focus};
    const portico_window_headless_desc opts = {.width = 77,
                                               .start = input_start,
                                               .ui = &ui,
                                               .user = &f,
                                               .on_event = edit_touch,
                                               .allow_skip = true};
    portico_window_headless *s = nullptr;
    OT_REQUIRE(portico_window_headless_create(&opts, &s));
    portico_window_event touch = {
        .type = PORTICO_WINDOW_EVENT_TOUCH,
        .touch = {.phase = PORTICO_WINDOW_TOUCH_DOWN, .id = 7, .primary = true}};
    OT_REQUIRE(portico_window_headless_push_event(s, &touch));
    OT_REQUIRE(portico_window_headless_push_event(
        s, &(portico_window_event){
               .type = PORTICO_WINDOW_EVENT_PREEDIT,
               .preedit = {.utf8 = "拼", .len = 3, .cursor = 99, .sel_lo = 1, .sel_hi = 4}}));
    OT_REQUIRE(portico_window_headless_step(s, 0));
    touch.touch.phase = PORTICO_WINDOW_TOUCH_UP;
    OT_EXPECT(!portico_window_headless_push_event(s, &touch));
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_EXPECT(portico_window_headless_last_presented(s)); /* changed clear colour */
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_EXPECT(!portico_window_headless_last_presented(s)); /* STATIC skipped */
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_EXPECT(!portico_window_headless_last_presented(s)); /* SKIP skipped despite RAF */
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_EXPECT(portico_window_headless_last_presented(s)); /* default restored */
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_EXPECT(
        portico_window_headless_last_presented(s)); /* last policy wins, RAF overrides STATIC */
    portico_window_surface surf = {};
    OT_EXPECT(!portico_window_get_native_surface(&surf));
    OT_REQUIRE(portico_window_headless_push_event(
        s, &(portico_window_event){.type = PORTICO_WINDOW_EVENT_DND,
                                   .dnd = {.text = "abc", .len = 3}}));
    OT_EXPECT(f.drops == 1);
    portico_window_headless_a11y_focus(s, 123);
    OT_EXPECT(portico_window_headless_is_closed(s));
    portico_window_headless_destroy(s);
}

int main(void) {
    check_input();
    check_foreign_posts();
    fixture f = {};
    portico_window_headless *other = nullptr;
    OT_REQUIRE(portico_window_headless_create(&(portico_window_headless_desc){}, &other));
    const portico_window_headless_desc opts = {.width = 80,
                                               .height = 60,
                                               .scale = 2,
                                               .start = start,
                                               .on_event = on_event,
                                               .stop = stop,
                                               .frame = frame,
                                               .user = &f};
    portico_window_headless *s = nullptr;
    OT_REQUIRE(!portico_window_headless_create(&opts, &s));
    OT_EXPECT(!s && f.starts == 1 && f.stops == 0 && f.posts == 1);
    f.accept = true;
    OT_REQUIRE(portico_window_headless_create(&opts, &s));
    OT_REQUIRE(portico_window_headless_push_event(
        s, &(portico_window_event){.type = PORTICO_WINDOW_EVENT_RESUMED}));
    OT_REQUIRE(portico_window_headless_push_event(
        s, &(portico_window_event){.type = PORTICO_WINDOW_EVENT_PAUSED}));
    OT_REQUIRE(portico_window_headless_push_event(
        s, &(portico_window_event){.type = PORTICO_WINDOW_EVENT_KEY,
                                   .keyboard = {.key = 'A', .pressed = true}}));
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_EXPECT(!portico_window_headless_is_closed(s));
    OT_REQUIRE(portico_window_headless_push_event(
        s, &(portico_window_event){.type = PORTICO_WINDOW_EVENT_RESIZE, .resize = {200, 100}}));
    OT_REQUIRE(portico_window_headless_step(s, 0));
    OT_EXPECT(portico_window_headless_is_closed(s));
    OT_EXPECT(portico_window_headless_frame_count(s) == 2 && f.frames == 2);
    OT_REQUIRE(portico_window_post_to_main_thread(teardown_job, &f) == 0);
    portico_window_headless_destroy(s);
    OT_REQUIRE(portico_window_headless_step(other, 0));
    OT_EXPECT(f.posts == 3);
    portico_window_headless_destroy(other);
    OT_EXPECT(f.starts == 2 && f.stops == 1);
    return OT_REPORT();
}
