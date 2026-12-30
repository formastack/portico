# app — the application shell: ui running in a native window.
#
# window (window, events, frame cadence) depends on gfx only; ui (headless UI
# engine) depends on no windowing system. This is the one library that links
# both, implementing window's UI-host seam (<portico/window/host.h>) over a ui context.

app_inc = include_directories('include')

app_lib = library('portico_app',
  'src/app.c',
  include_directories   : app_inc,
  c_static_args         : portico_static_args,
  c_args                : [devtools_cflag, '-DPORTICO_APP_BUILDING=1'],
  dependencies          : [window_dep, ui_dep],
  gnu_symbol_visibility : 'hidden',
  soversion             : portico_soname,
  version               : meson.project_version(),
  install               : true,
)

install_headers('include/portico/app.h', subdir : 'portico')

app_dep = declare_dependency(
  link_with           : app_lib,
  include_directories : app_inc,
  dependencies        : [window_dep, ui_dep],
  compile_args        : [devtools_cflag],
)

pkg.generate(
  libraries    : app_lib,
  name         : 'portico-app',
  filebase     : 'portico-app',
  description  : 'Application shell binding the UI engine to a native window',
  version      : meson.project_version(),
  requires     : ['portico-window' + portico_pkg_version, 'portico-ui' + portico_pkg_version],
  extra_cflags : [devtools_cflag],
)
