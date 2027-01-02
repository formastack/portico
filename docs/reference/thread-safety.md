# Thread Safety

## Independent services

- [Audio](../../libs/audio/include/portico/audio.h) has a single owner per
  stream. Serialize all operations, including close. The backend stops and
  joins device callbacks before close returns.
- [Gamepad](../../libs/gamepad/include/portico/gamepad.h) operations belong
  to the manager's thread. On Android, forward controller events on that
  thread. Copy borrowed state before the next poll or close.

## Window, UI, text and app contracts

| Surface | Threading rule |
|---------|----------------|
| `portico_window_run` / `portico_render_run` / `portico_app_run` | Owns the window main thread. All lifecycle callbacks (`start`, `build`, `record`, `on_event`, `feedback`, `stop`), `portico_window_request_animation_frame` (`Application::request_frame`), `portico_window_schedule_wake_ms`, `portico_window_set_frame_policy`, `portico_window_get_state`, `portico_window_get_native_surface`, `portico_window_set_caption_regions`, and `portico_window_set_cursor` are strictly window-thread-affine across Wayland, Win32, Cocoa, and Android ([ADR-0008](../adr/0008-framework-application-boundary-and-primitives.md), [ADR-0230](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0230-touch-modality-scroll-physics-and-android-host-integration.md)). On Win32, `portico_window_run` initializes a single-threaded COM/OLE apartment (`OleInitialize`) on the window main thread before `attach`/`start` and calls `OleUninitialize` after `detach`/`stop`, so WinRT/COM services (such as SMTC or shell integration) attached on that thread share a documented STA contract. |
| `portico_window_post_to_main_thread` / `portico_app_post` (`Application::post`) | Any thread may post. The owning thread runs accepted jobs exactly once in queue order, including during shutdown. Rejection leaves ownership with the caller. Post `portico_window_request_animation_frame` for a redraw. |
| `portico_window_a11y_prefs_query` | Thread-safe across all backends (including Android's mutex-guarded JNI preference cache). `portico_window_a11y_prefs_watch` callbacks always run on the window main thread. |
| `portico_window_supports` / `portico_window_backend_name` | Free-threaded static queries, safe before `portico_window_run`. |
| `portico_ui_*` / `optics_text_*` | Single-threaded per context. Refcounts on `portico_ui_scene_snapshot` and `optics_text_ctx` are atomic, but mutation and frame building belong to the context's owning thread. |
| `portico_window_headless_*` / `portico_render_headless_*` / `portico_app_headless_*` | Per-session thread-local binding; independent headless sessions may run concurrently on separate threads without cross-talk. |


During a headless callback a post targets that session. Otherwise an
active native loop takes priority. With only headless sessions, the
caller targets its most recent live session. A worker with no binding
requires a single unambiguous session. Teardown rejects new posts before
draining accepted work. Keep callback data live until invocation.

The window thread runs native `attach`, `frame` and `detach` callbacks.
An asynchronous [presenter](../../libs/window/include/portico/window/presentation.h)
publishes on that thread. A single consumer claims and draws each selected
frame. The host joins the worker before detaching the surface. See
[snapshot activation](../explanation/scene-snapshots.md) for the distinction
between publication and presentation.

Graphical resources follow the [Optics synchronization contract](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/reference/thread-safety.md).
