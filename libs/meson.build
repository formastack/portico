# Build only the components selected for this SDK.
portico_soname = meson.project_version()
opt_devtools = get_option('devtools').enable_auto_if(get_option('debug')).enabled()
devtools_cflag = '-DPORTICO_DEVTOOLS_ENABLED=' + (opt_devtools ? '1' : '0')
portico_static_args = []
if host_machine.system() == 'windows'
  foreach mod : ['GFX', 'TEXT']
    portico_static_args += '-DOPTICS_' + mod + '_STATIC=1'
  endforeach
  foreach mod : ['WINDOW', 'AUDIO', 'GAMEPAD', 'RENDER', 'UI', 'APP']
    portico_static_args += '-DPORTICO_' + mod + '_STATIC=1'
  endforeach
endif

# Cargo already owns the dependency graph. Each -sys crate builds just
# its own native component and receives upstream .pc paths through DEP_*.
if component != 'sdk'
  if component == 'render' or component == 'ui'
    gfx_dep = dependency('optics-gfx', version : optics_pkg_version)
  endif
  if component == 'render'
    window_dep = dependency('portico-window', version : portico_pkg_version)
  elif component == 'ui'
    text_dep = dependency('optics-text', version : optics_pkg_version)
  elif component == 'app'
    render_dep = dependency('portico-render', version : portico_pkg_version)
    ui_dep = dependency('portico-ui', version : portico_pkg_version)
  endif
  subdir(component)
  subdir_done()
endif

portico_libraries = ['window']
portico_compile_args = ['-DPORTICO_HAVE_WINDOW=1']
if opt_audio
  portico_libraries += ['audio']
  portico_compile_args += '-DPORTICO_HAVE_AUDIO=1'
endif
if opt_gamepad
  portico_libraries += ['gamepad']
  portico_compile_args += '-DPORTICO_HAVE_GAMEPAD=1'
endif
if opt_render
  portico_libraries += ['render']
  portico_compile_args += '-DPORTICO_HAVE_RENDER=1'
endif
if opt_ui
  portico_libraries += ['ui', 'app']
  portico_compile_args += ['-DPORTICO_HAVE_UI=1', '-DPORTICO_HAVE_APP=1', devtools_cflag]
endif
portico_requires = []
foreach mod : portico_libraries
  subdir(mod)
  portico_requires += 'portico-' + mod + portico_pkg_version
endforeach

portico_deps = [window_dep]
if opt_audio
  portico_deps += audio_dep
endif
if opt_gamepad
  portico_deps += gamepad_dep
endif
if opt_render
  portico_deps += render_dep
endif
if opt_ui
  portico_deps += [ui_dep, app_dep]
endif
install_headers('../include/portico/portico.h', subdir : 'portico')
portico_dep = declare_dependency(
  include_directories : include_directories('../include'),
  dependencies : portico_deps,
  compile_args : portico_compile_args,
)
pkg.generate(
  libraries : portico_dep,
  name : 'portico',
  filebase : 'portico',
  description : 'A cross-platform framework for native applications.',
  version : meson.project_version(),
  requires : portico_requires,
  extra_cflags : portico_compile_args,
)
