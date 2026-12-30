gs_shader_dir = fs.relative_to(meson.current_build_dir(), meson.global_build_root())
gs_slangc = find_program('slangc', required : get_option('tests'))
if not gs_slangc.found()
  subdir_done()
endif
# A fragment shader you can edit, drawn into a real window (ADR-0200).
sw_shaders = []
sw_stages = [
  ['shader_window.vert', 'vertex'],
  ['shader_window.frag', 'fragment'],
]
foreach s : sw_stages
  sw_shaders += custom_target('sw_@0@_spv'.format(s[0].underscorify()),
    input   : s[0] + '.slang',
    output  : s[0] + '.spv',
    command : [gs_slangc, '@INPUT@',
               '-target', 'spirv', '-profile', 'spirv_1_6', '-Wno-41012',
               '-entry', 'main', '-stage', s[1],
               '-o', '@OUTPUT@'],
  )
endforeach
