/* Nested message pumps must not intercept accepted work. A failed OLE
 * initialization must not uninitialize the host's COM apartment. */
#define WIN32_LEAN_AND_MEAN
#include "optics_test.h"
#include <objbase.h>
#include <portico/window.h>
#include <windows.h>

typedef struct session {
    DWORD thread;
    unsigned frames, posts, detaches;
} session;

static void run_job(void *user) {
    session *s = user;
    OT_EXPECT(GetCurrentThreadId() == s->thread);
    OT_EXPECT(s->detaches == 0);
    ++s->posts;
}

static DWORD WINAPI worker(void *user) {
    return portico_window_post_to_main_thread(run_job, user) == 0 ? 0 : 1;
}

static bool attach(void *user, const portico_window_surface *surface) {
    OT_EXPECT(surface->kind == PORTICO_WINDOW_SURFACE_WIN32 && surface->window);
    HANDLE producer = CreateThread(nullptr, 0, worker, user, 0, nullptr);
    OT_REQUIRE(producer);
    OT_REQUIRE(WaitForSingleObject(producer, 2000) == WAIT_OBJECT_0);
    DWORD status;
    OT_REQUIRE(GetExitCodeThread(producer, &status) && status == 0);
    CloseHandle(producer);
    /* A modal loop can consume thread messages before the main pump runs. */
    MSG msg;
    while (PeekMessageW(&msg, (HWND)(intptr_t)-1, WM_APP, 0xbfff, PM_REMOVE))
        DispatchMessageW(&msg);
    return true;
}

static bool frame(void *user, const portico_window_surface *surface,
                  const portico_window_input *input) {
    (void)surface;
    (void)input;
    session *s = user;
    OT_EXPECT(s->posts == 1);
    ++s->frames;
    OT_EXPECT(portico_window_post_to_main_thread(run_job, s) == 0);
    portico_window_close();
    return true;
}

static void detach(void *user) {
    session *s = user;
    OT_EXPECT(s->posts == 2);
    OT_EXPECT(portico_window_post_to_main_thread(run_job, s) == -1);
    ++s->detaches;
}

int main(void) {
    OT_REQUIRE_CONFORMS();
    OT_REQUIRE(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    for (int i = 0; i < 2; ++i) {
        session s = {.thread = GetCurrentThreadId()};
        const portico_window_opts opts = {.width = 160,
                                          .height = 120,
                                          .user = &s,
                                          .attach = attach,
                                          .frame = frame,
                                          .detach = detach};
        OT_EXPECT(portico_window_run(&opts) == 0);
        OT_EXPECT(s.frames == 1 && s.detaches == 1 && s.posts == 2);
        APTTYPE type;
        APTTYPEQUALIFIER qualifier;
        OT_EXPECT(SUCCEEDED(CoGetApartmentType(&type, &qualifier)) && type == APTTYPE_MTA);
    }
    CoUninitialize();
    return OT_REPORT();
}
