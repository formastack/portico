window_src = '../../window/src'
input_src = window_src / 'input'
frame_src = '../src/frame'
render_test_inc = [include_directories('../src', window_src), render_inc, window_inc]
foreach source, helpers : {
  'frame/test_backing.c': [],
  'frame/test_frame_mailbox.c': [frame_src / 'frame_mailbox.c'],
  'frame/test_frame_pipeline_seam.c': [
    input_src / 'event.c', window_src / 'frame/display_pacer.c',
    frame_src / 'frame_mailbox.c', window_src / 'platform_wakeup.c',
  ],
}
  name = fs.stem(source)
  exe = executable(name, source, helpers,
    include_directories : render_test_inc,
    dependencies : [gfx_dep, m_dep, optics_test_dep, threads_dep],
  )
  test(name, exe, suite : 'unit')
endforeach

exe = executable('test_window_headless_lifecycle', 'test_window_headless_lifecycle.c',
  dependencies : [render_dep, optics_test_dep],
)
test('window_headless_lifecycle', exe, suite : 'e2e')
lifecycle_tests += exe
# Hidden frame helpers are linked into the readback and damage scenarios.
exe_frame_capture = executable('test_frame_capture',
  'frame/test_frame_capture.c', frame_src / 'frame_capture.c',
  include_directories : render_test_inc,
  dependencies        : [render_dep, gfx_test_dep],
)
test('frame_capture', exe_frame_capture, suite : 'integration')

exe_present_damage = executable('test_present_damage',
  'frame/test_present_damage.c', frame_src / 'frame_mailbox.c',
  include_directories : render_test_inc,
  dependencies        : gfx_test_dep,
)
test('present_damage', exe_present_damage, suite : 'integration')

# Native window conformance (ADR-0202).
if window_backend != 'none'
  conformance_deps = [render_dep, optics_test_dep]
  if host_machine.system() != 'windows'
    conformance_deps += threads_dep
  endif
  conformance_sources = files('test_window_conformance.c')
  if window_backend == 'wayland'
    conformance_deps += pointer_test_dep
  endif
  exe_window_conformance = executable('test_window_conformance',
    conformance_sources,
    include_directories : [window_inc],
    dependencies        : conformance_deps,
  )
  test('window_conformance', exe_window_conformance,
    suite   : 'conformance',
    timeout : 30,
  )
endif

if window_backend == 'wayland'
test('wayland_client_frame', exe_window_conformance,
  args        : ['--client-frame'],
  suite       : 'conformance',
  timeout     : 30,
  is_parallel : false,
)
exe_wayland_configure_order = executable('test_wayland_configure_order',
  'wayland/test_wayland_configure_order.c',
  dependencies : [render_dep, optics_test_dep, threads_dep],
)
test('wayland_configure_order', py,
  args        : ['-B', files('wayland/check_wayland_configure_order.py'), exe_wayland_configure_order],
  suite       : 'conformance',
  timeout     : 25,
  is_parallel : false,
)
# A static link also pulls in the real frame object. Redirect the window
# library's calls at link time so the fault injector has its own symbol.
static_link = get_option('default_library') == 'static'
begin_frame = 'optics_gfx_surface_begin_frame'
exe_wayland_frame_failure = executable('test_wayland_frame_failure',
  'wayland/test_wayland_frame_failure.c',
  dependencies   : [render_dep, optics_test_dep, cc.find_library('dl', required : false)],
  c_args         : static_link ? ['-D' + begin_frame + '=__wrap_' + begin_frame] : [],
  link_args      : static_link ? ['-Wl,--wrap=' + begin_frame] : [],
  export_dynamic : not static_link,
)
foreach mode : ['inline', 'presenter']
  test('wayland_frame_failure_' + mode, exe_wayland_frame_failure,
    args        : [mode],
    suite       : 'conformance',
    timeout     : 15,
    is_parallel : false,
  )
endforeach

present_frame = 'optics_gfx_frame_present'
slow_present = executable('test_wayland_slow_present',
  'wayland/test_wayland_slow_present.c',
  dependencies   : [render_dep, optics_test_dep, cc.find_library('dl', required : false)],
  c_args         : static_link ? ['-D' + present_frame + '=__wrap_' + present_frame] : [],
  link_args      : static_link ? ['-Wl,--wrap=' + present_frame] : [],
  export_dynamic : not static_link,
)
test('wayland_slow_present', slow_present,
  suite : 'conformance', timeout : 20, is_parallel : false,
)

endif
