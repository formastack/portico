test_gamepad = executable('test_gamepad', ['test_gamepad.c', '../src/gamepad.c'],
  include_directories : gamepad_inc, c_args : ['-DPORTICO_GAMEPAD_STATIC=1'])
test('gamepad_connections', test_gamepad, suite : 'unit')
lifecycle_tests += test_gamepad

if host_machine.system() == 'linux'
  test_evdev = executable('test_evdev', ['test_evdev.c', '../src/gamepad.c', '../src/evdev.c'],
    include_directories : gamepad_inc)
  test('gamepad_evdev', test_evdev, suite : 'unit')
  lifecycle_tests += test_evdev
endif

if host_machine.system() == 'windows'
  xinput = executable('test_xinput', ['test_xinput.c', '../src/gamepad.c', '../src/xinput.c'],
    include_directories : gamepad_inc, dependencies : [optics_test_dep],
    c_args : ['-DPORTICO_GAMEPAD_STATIC=1'])
  test('gamepad_xinput', xinput, suite : 'unit')
  xinput_device = executable('test_xinput_device', 'test_xinput_device.c',
    dependencies : [gamepad_dep, optics_test_dep] + gamepad_deps,
    c_args : get_option('default_library') == 'static' ? ['-DPORTICO_GAMEPAD_STATIC=1'] : [])
  test('gamepad_xinput_device', xinput_device, suite : 'integration')
endif
