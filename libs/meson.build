# Build only the components selected for this SDK.
portico_soname = meson.project_version()
opt_devtools = get_option('devtools').enable_auto_if(get_option('debug')).enabled()
devtools_cflag = '-DPORTICO_DEVTOOLS_ENABLED=' + (opt_devtools ? '1' : '0')
portico_static_args = []
if host_machine.system() == 'windows'
  foreach mod : ['GFX', 'TEXT']
    portico_static_args += '-DOPTICS_' + mod + '_STATIC=1'
  endforeach
  foreach mod : ['WINDOW', 'UI', 'APP']
    portico_static_args += '-DPORTICO_' + mod + '_STATIC=1'
  endforeach
endif

portico_libraries = ['window']
portico_compile_args = ['-DPORTICO_HAVE_WINDOW=1']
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
  description : 'Cross-platform framework for native applications',
  version : meson.project_version(),
  requires : portico_requires,
  extra_cflags : portico_compile_args,
)
