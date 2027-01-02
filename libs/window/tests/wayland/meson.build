# The pinned listener contract is independent of the local protocol versions.
listeners = files('test_wayland_listeners.py')
test('wayland_listeners', py, args : ['-B', listeners], suite : 'lint')

if window_backend != 'wayland'
  subdir_done()
endif

# Regenerate only on request, using exactly the inputs to wl.scan_xml.
wl_data = wl_client_dep.get_variable(pkgconfig : 'pkgdatadir', internal : 'pkgdatadir', default_value : '')
if wl_data != ''
  protocol_version = dependency('wayland-protocols').version()
  run_target('update-wayland-listeners',
    command : [py, '-B', listeners, '--update', protocol_version, wl_data / 'wayland.xml', window_protocols],
  )
endif

exe = executable('test_wayland_pulse', 'test_wayland_pulse.c',
  include_directories : src_inc,
  dependencies : [optics_test_dep, threads_dep],
)
test('wayland_pulse', exe, suite : 'unit')

wl_src = '../../src/wayland'
exe = executable('test_wayland_pace_trace',
  'test_wayland_pace_trace.c', wl_src / 'pace_trace.c',
  include_directories : window_test_inc,
  dependencies : optics_test_dep,
)
test('test_wayland_pace_trace', exe, suite : 'unit')

test('wayland_pace_collector_selftest', py,
  args : ['-B', files('test_wayland_pace.py'), 'Capture'],
  suite : 'tooling',
)
test('wayland_pace_analyzer', py,
  args : ['-B', files('test_wayland_pace.py'), 'Analyze'],
  suite : 'tooling',
)

transfer = executable('test_wayland_transfer', 'test_wayland_transfer.c',
  wl_src / 'transfer.c', '../../src/time.c', '../../src/fd_observe.c', portico_window_proto_src,
  include_directories : window_test_inc + [include_directories('../..')],
  c_args : ['-DPORTICO_WINDOW_BACKEND_WAYLAND=1'],
  dependencies : [optics_test_dep, wl_client_dep, xkb_dep, threads_dep],
)
test('wayland_transfer', transfer, suite : 'integration', timeout : 10)

wl_server = dependency('wayland-server', required : false)
if wl_server.found()
  # Exercise each protocol over a private Wayland server.
  wayland_inc = window_test_inc + [include_directories('../..')]
  wayland_args = ['-DPORTICO_WINDOW_BACKEND_WAYLAND=1']
  wayland_deps = [optics_test_dep, wl_server, wl_client_dep]
  input_src = '../../src/input'
  foreach name, sources : {
    'wayland_toplevel': [
      wl_src / 'pace_trace.c', '../../src/time.c',
      wl_src / 'toplevel.c', wl_src / 'seat.c', wl_src / 'tablet.c', wl_src / 'ime.c',
      input_src / 'event.c', input_src / 'platform_input.c', input_src / 'platform_keymap.c',
      input_src / 'platform_text.c',
    ],
    'wayland_ime': [
      wl_src / 'ime.c', input_src / 'platform_input.c', input_src / 'platform_text.c',
      input_src / 'event.c',
    ],
  }
    exe = executable('test_' + name, 'test_' + name + '.c', sources, '../../src/fd_observe.c', portico_window_proto_src,
      include_directories : wayland_inc,
      c_args : wayland_args,
      dependencies : wayland_deps + [xkb_dep],
    )
    test(name, exe, suite : 'integration', timeout : 10)
  endforeach

  exe = executable('test_wayland_cursor', 'test_wayland_cursor.c',
    input_src / 'cursor.c', wl_src / 'cursor.c', wl_src / 'tablet.c',
    input_src / 'event.c', '../../src/fd_observe.c', portico_window_proto_src,
    include_directories : wayland_inc,
    c_args : wayland_args,
    dependencies : wayland_deps + [wl_cursor_dep, xkb_dep],
  )
  test('wayland_cursor', exe, suite : 'integration', timeout : 10,
    env : ['XCURSOR_THEME=default', 'XCURSOR_SIZE=24'],
  )
endif

native_wayland = executable('test_native_window', 'test_native_window.c',
  dependencies : [window_dep, pointer_test_dep, optics_test_dep],
)
test('native_wayland', native_wayland, suite : 'conformance', timeout : 15, is_parallel : false)

exe = executable('test_wayland_presenter', 'test_wayland_presenter.c',
  dependencies : [window_dep, optics_test_dep, threads_dep],
)
test('wayland_presenter', exe, suite : 'conformance', timeout : 15, is_parallel : false)

viewport = executable('test_wayland_viewport', 'test_wayland_viewport.c',
  dependencies : [window_dep, wl_client_dep, optics_test_dep],
)
test('wayland_viewport', py,
  args : ['-B', files('check_wayland_viewport.py'), viewport],
  suite : 'conformance', timeout : 15, is_parallel : false,
)
