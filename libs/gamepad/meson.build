gamepad_inc = include_directories('include')
gamepad_deps = []
if host_machine.system() == 'linux'
  gamepad_backend = 'src/evdev.c'
elif host_machine.system() == 'windows'
  gamepad_backend = 'src/xinput.c'
  gamepad_deps += cc.find_library('xinput1_4')
elif host_machine.system() == 'android'
  gamepad_backend = 'src/android.c'
  gamepad_deps += cc.find_library('android')
else
  error('Unsupported gamepad backend')
endif
gamepad_lib = library('portico_gamepad', 'src/gamepad.c', gamepad_backend,
  include_directories : gamepad_inc,
  dependencies : gamepad_deps,
  c_static_args : portico_static_args,
  c_args : ['-DPORTICO_GAMEPAD_BUILDING=1'],
  gnu_symbol_visibility : 'hidden',
  soversion : portico_soname,
  version : meson.project_version(),
  install : true,
)
install_headers('include/portico/gamepad.h', subdir : 'portico')
gamepad_dep = declare_dependency(link_with : gamepad_lib, include_directories : gamepad_inc)
pkg.generate(
  libraries : gamepad_lib,
  name : 'portico-gamepad',
  filebase : 'portico-gamepad',
  description : 'Native gamepad state, button transitions and connection discovery',
  version : meson.project_version(),
)
