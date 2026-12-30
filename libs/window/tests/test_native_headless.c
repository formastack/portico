#include "optics_test.h"
#include <portico/window.h>
#include <pthread.h>

typedef struct fixture {
    unsigned starts, stops, frames, posts;
    bool accept;
} fixture;
static portico_window_event_disposition on_event(portico_window_event *ev, void *user) {
    (void)user;
    if (ev->type == PORTICO_WINDOW_EVENT_RESUMED || ev->type == PORTICO_WINDOW_EVENT_PAUSED) {
        OT_EXPECT(ev->flags & PORTICO_WINDOW_EVENT_F_UNDROPPABLE);
        ev->flags = 0;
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

int main(void) {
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
