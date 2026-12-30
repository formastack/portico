/* A presenter can still need a synchronous message from the HWND owner
 * while that owner is shutting down. Bound the send even on regression. */
#define WIN32_LEAN_AND_MEAN
#include "optics_test.h"
#include <portico/window/presentation.h>
#include <portico/window/state.h>
#include <windows.h>

typedef struct session {
    DWORD owner;
    HWND window;
    HANDLE closing;
    portico_window_ticket ticket;
    portico_window_result result;
    bool published, sent, posted, detached, shutdown;
} session;

static portico_window_result configure(void *user, const portico_window_surface *surface,
                                       const portico_window_ui_services *services, bool dark) {
    (void)services;
    (void)dark;
    session *s = user;
    s->window = surface->window;
    return PORTICO_WINDOW_OK;
}

static void allow_finish(void *user) {
    session *s = user;
    OT_EXPECT(GetCurrentThreadId() == s->owner);
    SetEvent(s->closing);
}

static portico_window_event_disposition on_event(portico_window_event *event, void *user) {
    if (event->type == PORTICO_WINDOW_EVENT_CLOSE)
        OT_EXPECT(portico_window_post_to_main_thread(allow_finish, user) == 0);
    return PORTICO_WINDOW_EVENT_PASS;
}

static bool publish(void *user, const portico_window_ticket *ticket) {
    session *s = user;
    if (!s->published) {
        s->ticket = *ticket;
        s->published = true;
    }
    return true;
}

static const portico_window_ticket *claim(void *user) {
    return &((session *)user)->ticket;
}

static portico_window_result draw(void *user, const portico_window_commit *commit,
                                  portico_window_timing *timing) {
    (void)commit;
    (void)timing;
    session *s = user;
    s->posted = GetCurrentThreadId() != s->owner && PostMessageW(s->window, WM_CLOSE, 0, 0);
    if (!s->posted || WaitForSingleObject(s->closing, 3000) != WAIT_OBJECT_0)
        return PORTICO_WINDOW_FAILED;
    DWORD_PTR result = 0;
    s->sent = SendMessageTimeoutW(s->window, WM_GETTEXTLENGTH, 0, 0, SMTO_BLOCK, 1500, &result) &&
              result == 7;
    return s->result;
}

static portico_window_result detach(void *user) {
    session *s = user;
    OT_EXPECT(GetCurrentThreadId() == s->owner && IsWindow(s->window));
    OT_EXPECT(s->posted && s->sent && !s->detached && !s->shutdown);
    s->detached = true;
    return PORTICO_WINDOW_OK;
}

static void shutdown(void *user) {
    session *s = user;
    OT_EXPECT(s->detached && !s->shutdown);
    s->shutdown = true;
}

static void run(portico_window_result result) {
    session s = {.owner = GetCurrentThreadId(), .result = result};
    s.closing = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    OT_REQUIRE(s.closing);
    const portico_window_presenter presenter = {.user = &s,
                                                .threaded = true,
                                                .has_content = true,
                                                .configure = configure,
                                                .publish = publish,
                                                .claim = claim,
                                                .draw = draw,
                                                .detach = detach,
                                                .shutdown = shutdown};
    const portico_window_opts opts = {.user = &s,
                                      .on_event = on_event,
                                      .title = "Portico",
                                      .width = 200,
                                      .height = 160,
                                      .presenter = &presenter};
    OT_EXPECT(portico_window_run(&opts) == (result == PORTICO_WINDOW_OK ? 0 : 1));
    OT_EXPECT(s.shutdown);
    CloseHandle(s.closing);
}

int main(void) {
    OT_REQUIRE_CONFORMS();
    run(PORTICO_WINDOW_OK);
    run(PORTICO_WINDOW_DEVICE_LOST);
    return OT_REPORT();
}
