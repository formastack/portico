window_src = '../src'
src_inc = include_directories(window_src)
window_test_inc = [window_inc, src_inc]
window_test_deps = [window_dep, m_dep, optics_test_dep]

foreach name : [
  'test_version',
  'test_app_api',
  'test_win32_frame',
  'test_drag_actions',
  'test_uri',
  'test_clock',
  'test_a11y_prefs',
  'test_android_recovery',
]
  exe = executable(name, name + '.c',
    dependencies : window_test_deps,
    include_directories : window_test_inc,
  )
  test(name, exe, suite : 'unit')
endforeach

# Match the library's detection of the AT-SPI and portal bridges (ADR-0191).
cap_c_args = []
if host_machine.system() == 'linux' and sd_dep.found()
  cap_c_args = ['-DPORTICO_WINDOW_HAVE_ATSPI=1', '-DPORTICO_WINDOW_HAVE_PORTAL_WATCH=1']
endif
exe = executable('test_capability', 'test_capability.c',
  dependencies : window_test_deps,
  include_directories : window_inc,
  c_args : cap_c_args,
)
test('test_capability', exe, suite : 'unit')

if host_machine.system() == 'linux'
  # The gsettings query is specific to the Linux backend.
  exe = executable('test_theme', 'test_theme.c', dependencies : window_test_deps)
  test('test_theme', exe, suite : 'unit')
endif

# Hidden helpers are compiled into their tests. Keep the threaded cases separate.
input_src = window_src / 'input'
frame_src = window_src / 'frame'

# Android framework substitutes stay private to the host tests.
android_service_sources = [
  window_src / 'android/back.c',
  window_src / 'android/accessibility.c', window_src / 'android/clipboard.c',
  window_src / 'android/ime.c', window_src / 'a11y/a11y_util.c',
  window_src / 'platform_wakeup.c', input_src / 'event.c', input_src / 'platform_input.c',
  input_src / 'platform_text.c',
]
android_services = executable('test_android_services',
  'android/test_android_services.c', android_service_sources,
  include_directories : [include_directories('android/fake'), window_test_inc],
  c_args : ['-DPORTICO_WINDOW_BUILDING=1'],
  dependencies : [m_dep, optics_test_dep, threads_dep],
)
test('test_android_services', android_services, suite : 'unit')

if host_machine.system() == 'linux'
  # Drive the Android backend with a deterministic looper and display clock.
  android_loop = executable('test_android_loop',
    'android/test_android_loop.c',
    window_src / 'app.c', window_src / 'app_headless.c',
    window_src / 'android/run.c', window_src / 'android/presenter.c',
    window_src / 'android/a11y_prefs.c', frame_src / 'display_pacer.c', android_service_sources,
    include_directories : [include_directories('android/loop', 'android/fake'), window_test_inc],
    c_args : ['-DPORTICO_WINDOW_BUILDING=1', '-DPORTICO_WINDOW_BACKEND_ANDROID=1'],
    dependencies : [m_dep, optics_test_dep, threads_dep],
  )
  test('test_android_loop', android_loop, suite : 'integration', timeout : 10)
  lifecycle_tests += android_loop
endif

foreach source, helpers : {
  'test_a11y_util.c': [window_src / 'a11y/a11y_util.c', input_src / 'platform_text.c'],
  'input/test_platform_text.c': [input_src / 'platform_text.c'],
  'input/test_platform_input.c': [
    input_src / 'platform_input.c', input_src / 'platform_text.c', input_src / 'event.c',
  ],
  'input/test_event.c': [input_src / 'event.c'],
  'frame/test_display_pacer.c': [frame_src / 'display_pacer.c'],
}
  name = fs.stem(source)
  exe = executable(name, source, helpers,
    include_directories : window_test_inc,
    dependencies : [m_dep, optics_test_dep],
  )
  test(name, exe, suite : 'unit')
endforeach


exe = executable('test_platform_wakeup', 'test_platform_wakeup.c', window_src / 'platform_wakeup.c',
  include_directories : window_test_inc,
  dependencies : [m_dep, optics_test_dep, threads_dep],
)
test('test_platform_wakeup', exe, suite : 'unit')
foreach source, helpers : {
  'input/test_platform_keymap.c': [input_src / 'platform_keymap.c'],
  'frame/test_surface_geometry.c': [],
}
  name = fs.stem(source)
  exe = executable(name, source, helpers,
    include_directories : window_test_inc,
    dependencies : [m_dep, optics_test_dep],
  )
  test(name, exe, suite : 'unit')
endforeach

cursor_test = executable('test_cursor', 'input/test_cursor.c', input_src / 'cursor.c',
  include_directories : window_test_inc,
  c_args : ['-DPORTICO_WINDOW_BUILDING=1'],
  dependencies : [optics_test_dep],
)
test('test_cursor', cursor_test, suite : 'unit')
lifecycle_tests += cursor_test

lifecycle_tests += exe

if host_machine.system() == 'linux' and sd_dep.found()
  dbus_session = find_program('dbus-run-session', required : false)
  if dbus_session.found()
    settings_test = executable('test_portal_settings', 'test_portal_settings.c',
      window_src / 'linux/portal_settings.c', window_src / 'linux/theme_watch_portal.c', window_src / 'fd_observe.c',
      window_src / 'linux/theme.c', window_src / 'linux/a11y_prefs.c', window_src / 'platform_wakeup.c',
      include_directories : window_test_inc,
      c_args : ['-DPORTICO_WINDOW_HAVE_PORTAL_WATCH=1'],
      link_args : ['-Wl,--wrap=sd_bus_set_method_call_timeout'],
      dependencies : [optics_test_dep, sd_dep, threads_dep],
    )
    test('portal_settings', dbus_session,
      args : ['--', settings_test, '--private-bus'],
      suite : 'integration', timeout : 15,
    )
    portal_test = executable('test_file_dialog_portal', 'test_file_dialog_portal.c',
      dependencies : [window_dep, optics_test_dep, sd_dep, threads_dep],
    )
    test('file_dialog_portal', dbus_session,
      args : ['--', portal_test, '--private-bus'],
      suite : 'integration',
      timeout : 15,
    )
    # Exercise the same private poll hooks used by the Wayland event loop.
    atspi_test = executable('test_a11y_atspi', 'test_a11y_atspi.c',
      window_src / 'version.c', window_src / 'linux/a11y_atspi.c', window_src / 'a11y/a11y_util.c',
      input_src / 'platform_text.c',
      include_directories : window_test_inc,
      c_args : ['-DPORTICO_WINDOW_HAVE_ATSPI=1'],
      dependencies : [optics_test_dep, sd_dep, threads_dep],
    )
    test('a11y_atspi', dbus_session,
      args : ['--', atspi_test, '--private-bus'],
      suite : 'integration',
      timeout : 15,
    )
  endif
endif

subdir('wayland')

native_headless = executable('test_native_headless', 'test_native_headless.c',
  dependencies : [window_dep, optics_test_dep, threads_dep],
)
test('native_headless', native_headless, suite : 'e2e')
lifecycle_tests += native_headless

if window_backend == 'win32'
  foreach name : ['native_win32', 'win32_input', 'win32_geometry', 'win32_presenter']
    exe = executable('test_' + name, 'test_' + name + '.c',
      include_directories : window_test_inc,
      dependencies : [window_dep, optics_test_dep, cc.find_library('ole32'), cc.find_library('user32')],
    )
    test(name, exe, suite : 'conformance', timeout : 20)
  endforeach
endif
