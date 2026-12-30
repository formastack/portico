# Thread Safety

## Window, UI, text and app contracts

| Surface | Threading rule |
|---------|----------------|
| `portico_window_run` / `portico_app_run` | Owns the window main thread. All lifecycle callbacks (`start`, `build`, `record`, `on_event`, `feedback`, `stop`), `portico_window_request_animation_frame` (`Application::request_frame`), `portico_window_schedule_wake_ms`, `portico_window_get_state`, and `portico_window_set_cursor` are strictly window-thread-affine across Wayland, Win32, Cocoa, and Android ([ADR-0230](https://github.com/ming2k/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0230-touch-modality-scroll-physics-and-android-host-integration.md)). |
| `portico_window_post_to_main_thread` / `portico_app_post` (`Application::post`) | Free-threaded. The single cross-thread wakeup channel into an active window loop; callbacks run FIFO on the window main thread. To wake the loop for a redraw from a worker thread or OS callback, post `portico_window_request_animation_frame` (`Application::post(Application::request_frame)`). |
| `portico_window_a11y_prefs_query` | Thread-safe across all backends (including Android's mutex-guarded JNI preference cache). `portico_window_a11y_prefs_watch` callbacks always run on the window main thread. |
| `portico_window_supports` / `portico_window_backend_name` | Free-threaded static queries, safe before `portico_window_run`. |
| `portico_ui_*` / `optics_text_*` | Single-threaded per context. Refcounts on `portico_ui_scene_snapshot` and `optics_text_ctx` are atomic, but mutation and frame building belong to the context's owning thread. |
| `portico_window_headless_*` / `portico_app_headless_*` | Per-session thread-local binding; independent headless sessions may run concurrently on separate threads without cross-talk. |


The window thread owns frame construction. Graphical resources follow the [Optics synchronization contract](https://github.com/ming2k/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/reference/thread-safety.md).
