# examples/getting_started — minimal, single-concept starters (ADR-0171).

if opt_ui
  executable('hello_app',
    'hello_app.c',
    dependencies : [app_dep, window_dep, ui_dep],
    install      : false,
  )
endif

executable('canvas_window',
  'canvas_window.c',
  dependencies : [render_dep, gfx_dep, m_dep],
  install : false,
)

if not gfx_vulkan or not gs_slangc.found()
  subdir_done()
endif

executable('shader_window',
  ['shader_window.c', sw_shaders],
  c_args       : ['--embed-dir=' + gs_shader_dir],
  dependencies : [render_dep, gfx_dep, vulkan_dep, m_dep],
  install      : false,
)
