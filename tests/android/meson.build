# A shared Portico test also needs its external Optics DSOs. Native tests
# use either uninstalled pkg-config paths or a staged SDK under qualification.
android_runner = files('run.py')
shared = get_option('default_library') != 'static'
android_libs = []
if shared
  android_optics = {'gfx': gfx_dep}
  if opt_ui
    android_optics += {'text': text_dep}
  endif
  foreach module, dep : android_optics
    name = 'liboptics_' + module + '.so'
    path = dep.get_variable(pkgconfig : 'libdir') / name
    if not fs.is_file(path)
      path = dep.get_variable(pkgconfig : 'prefix') / 'libs' / module / name
    endif
    android_libs += [path]
  endforeach
endif

win = '../../libs/window'
if shared
  android_libs += [window_lib]
endif
foreach name, sources : {
  'capability': [win / 'tests/test_capability.c'],
  'android_recovery': [win / 'tests/test_android_recovery.c'],
  'platform_input': [
    win / 'tests/input/test_platform_input.c', win / 'src/input/platform_input.c',
    win / 'src/input/platform_text.c', win / 'src/input/event.c',
  ],
  'a11y_util': [
    win / 'tests/test_a11y_util.c', win / 'src/a11y/a11y_util.c', win / 'src/input/platform_text.c',
  ],
}
  deps = [gfx_test_dep, vulkan_dep, threads_dep]
  if name == 'capability'
    deps += [window_dep]
  endif
  native_test = executable('test_' + name, sources,
    dependencies : deps,
    include_directories : [window_inc, include_directories(win / 'src')],
  )
  test(name, py,
    args : [android_runner, native_test] + android_libs,
    suite : 'android', is_parallel : false, timeout : 120,
  )
endforeach

if opt_ui
  if shared
    android_libs += [ui_lib, app_lib]
  endif
  ui_tests = '../../libs/ui/tests'
  app_tests = '../../libs/app/tests'
  foreach name, sources : {
    'textedit': [ui_tests / 'widgets/test_textedit.c'],
    'clipboard': [ui_tests / 'input/test_clipboard.c'],
    'a11y_activate': [ui_tests / 'a11y/test_a11y_activate.c'],
    'app_driver': [app_tests / 'test_app_driver.c', app_tests / 'ui_driver.c'],
    'app_headless_gpu': [app_tests / 'test_app_headless_gpu.c', app_tests / 'ui_driver.c'],
  }
    native_test = executable('test_' + name, sources,
      dependencies : [app_dep, ui_dep, text_dep, gfx_test_dep, threads_dep],
    )
    test(name, py,
      args : [android_runner, native_test] + android_libs,
      suite : 'android', is_parallel : false, timeout : 120,
    )
  endforeach
endif
