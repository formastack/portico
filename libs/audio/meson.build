# Device streams have no dependency on the window loop or renderer.
audio_inc = include_directories('include')
audio_deps = []
if host_machine.system() == 'linux'
  audio_source = 'src/pipewire.c'
  audio_deps += dependency('libpipewire-0.3', version : '>=0.3.50', include_type : 'system')
elif host_machine.system() == 'windows'
  audio_source = ['src/wasapi.c', 'src/wasapi_device.c']
  audio_deps += cc.find_library('ole32')
elif host_machine.system() == 'android'
  audio_source = 'src/aaudio.c'
  audio_deps += declare_dependency(link_args : '-laaudio')
else
  error('Unsupported audio backend')
endif

audio_lib = library('portico_audio',
  'src/audio.c', audio_source,
  include_directories   : audio_inc,
  c_static_args         : ['-DPORTICO_AUDIO_STATIC=1'],
  c_args                : ['-DPORTICO_AUDIO_BUILDING=1'],
  dependencies          : audio_deps,
  gnu_symbol_visibility : 'hidden',
  soversion             : portico_soname,
  version               : meson.project_version(),
  install               : true,
)
install_headers('include/portico/audio.h', subdir : 'portico')
audio_dep = declare_dependency(link_with : audio_lib, include_directories : audio_inc)
pkg.generate(
  libraries : audio_lib,
  name : 'portico-audio',
  filebase : 'portico-audio',
  description : 'Native interleaved PCM output streams',
  version : meson.project_version(),
)
