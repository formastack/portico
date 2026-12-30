render_inc = include_directories('include')
render_deps = [window_dep, gfx_dep, m_dep]
if portico_android
  render_deps += cc.find_library('log')
endif
render_lib = library('portico_render',
  'src/version.c', 'src/render.c', 'src/headless.c',
  'src/frame/frame_capture.c', 'src/frame/frame_mailbox.c',
  include_directories : [render_inc, include_directories('src')],
  c_static_args : portico_static_args,
  c_args : ['-DPORTICO_RENDER_BUILDING=1'],
  dependencies : render_deps,
  gnu_symbol_visibility : 'hidden',
  soversion : portico_soname,
  version : meson.project_version(),
  install : true,
)
install_headers('include/portico/render.h', subdir : 'portico')
install_headers('include/portico/render/headless.h', subdir : 'portico/render')
render_dep = declare_dependency(
  link_with : render_lib,
  include_directories : render_inc,
  dependencies : [window_dep, gfx_dep],
)
pkg.generate(
  libraries : render_lib,
  name : 'portico-render',
  filebase : 'portico-render',
  description : 'Optics presentation and offscreen rendering for Portico',
  requires : ['portico-window' + portico_pkg_version, gfx_dep],
  version : meson.project_version(),
)
