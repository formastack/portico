//! Smoke tests for the `app` binding that do not require a window:
//! Config construction, validation and controls outside an active session.

#![deny(rust_2018_idioms)]

// Keep this in a process without headless sessions. A worker may post to
// another thread's session when it is the only one in the process.
#[test]
fn runtime_controls_outside_active_loop_are_safe() {
    use portico_app::Application;

    assert_eq!(Application::geometry(), None);
    assert!(!Application::post(|| {}));
    Application::request_frame();
}

#[test]
fn config_new_succeeds_with_valid_title() {
    let cfg = portico_app::Config::new("test-app").expect("Config::new with a short ASCII title");
    // Round-trip a couple of builder options to make sure they chain.
    let cfg = cfg.size(640, 480).force_dark();
    let _ = cfg.app_id("org.portico.test").expect("app_id");
}

#[test]
fn config_new_rejects_embedded_nul() {
    // A NUL byte in the title would silently truncate when handed to C as a
    // CString; the binding surfaces that as an error rather than corrupting
    // the title silently.
    let r = portico_app::Config::new("bad\0title");
    assert!(r.is_err());
}

#[test]
fn config_app_id_rejects_embedded_nul() {
    let cfg = portico_app::Config::new("test-app").unwrap();
    assert!(cfg.app_id("bad\0id").is_err());
}

#[test]
fn config_roundtrip_is_panic_free() {
    // Honest name for what this checks: constructing and dropping a Config
    // (it cannot call Application::run from a unit test — no compositor).
    // The null-config rejection path of portico_app_run is covered by the C
    // test suite (libs/app/tests/test_host_binding.c), not here.
    let cfg = portico_app::Config::new("noop").unwrap();
    drop(cfg); // no panic on drop
}

#[test]
fn reexported_crates_are_reachable() {
    assert!(!portico_app::gfx::version().is_empty());
    assert!(!portico_app::ui::version().is_empty());
    assert!(!portico_app::window::version().is_empty());
    let mut spring = portico_app::ui::motion::Spring::new(0.0);
    spring.advance(
        100.0,
        portico_app::ui::motion::SpringParams::snappy(),
        1.0 / 60.0,
        false,
    );
    assert!(spring.value > 0.0);
}

#[test]
fn windowed_builder_exposes_pre_fold_event_hook() {
    // Compile-time contract: the windowed lifecycle builder mirrors the
    // headless builder's on_event hook (ADR-0107), without opening a window.
    let cfg = portico_app::Config::new("event-hook").unwrap();
    let _builder = portico_app::AppBuilder::new(cfg)
        .on_event(|_ev| true)
        .on_start(|_| true)
        .on_stop(|_| {});
}
