# Headless UI depends only on public Optics graphics and text APIs.
ui_inc = include_directories('include')

ui_sources = files(
  'src/core/alloc.c',
  'src/core/context.c',
  'src/core/frame.c',
  'src/core/id.c',
  'src/core/borrow.c',
  'src/core/memo.c',
  'src/store/store.c',
  'src/store/node.c',
  'src/layout/tree.c',
  'src/layout/solve.c',
  'src/layout/flex.c',
  'src/layout/grid.c',
  'src/input/input.c',
  'src/input/focus.c',
  'src/input/feedback.c',
  'src/input/clipboard.c',
  'src/input/dnd.c',
  'src/render/drawlist.c',
  'src/render/damage.c',
  'src/render/commands.c',
  'src/render/replay.c',
  'src/render/snapshot.c',
  'src/render/ghost.c',
  'src/render/icon_mask.c',
  'src/render/icon_registry.c',
  'src/style/style.c',
  'src/skin/skin.c',
  'src/skin/button.c',
  'src/skin/selectable.c',
  'src/skin/checkbox.c',
  'src/skin/slider.c',
  'src/skin/label.c',
  'src/skin/separator.c',
  'src/skin/icon.c',
  'src/skin/image.c',
  'src/skin/textedit.c',
  'src/skin/scrollbar.c',
  'src/widgets/button.c',
  'src/widgets/selectable.c',
  'src/widgets/label.c',
  'src/widgets/checkbox.c',
  'src/widgets/slider.c',
  'src/widgets/textedit/widget.c',
  'src/widgets/textedit/model.c',
  'src/widgets/textedit/input.c',
  'src/widgets/textedit/view.c',
  'src/widgets/scroll.c',
  'src/widgets/separator.c',
  'src/widgets/icon.c',
  'src/widgets/image.c',
  'src/widgets/viewport.c',
  'src/patterns/segmented.c',
  'src/patterns/virtual.c',
  'src/patterns/tab_strip.c',
  'src/patterns/split_pane.c',
  'src/patterns/datagrid.c',
  'src/patterns/tree_view.c',
  'src/patterns/menu.c',
  'src/patterns/nav.c',
  'src/patterns/combobox.c',
  'src/patterns/toast.c',
  'src/patterns/palette.c',
  'src/patterns/progress.c',
  'src/patterns/badge.c',
  'src/a11y/semantics.c',
  'src/a11y/announce.c',
  'src/place/place.c',
  'src/theme/theme.c',
  'src/text/seam.c',
)

if opt_devtools
  ui_sources += files(
    'src/devtools/devtools.c',
    'src/devtools/elements.c',
    'src/devtools/metrics.c',
    'src/devtools/input.c',
    'src/devtools/overlay.c',
  )
endif

ui_lib = library('portico_ui',
  ui_sources,
  include_directories   : ui_inc,
  # PORTICO_UI_DEBUG_BORROWS (ADR-0084): the borrowed-string registry is always
  # on in the shipped library — its cost is one bounded array walk per
  # label (nanoseconds) and its abort-on-violation catches the single
  # most common ui misuse (stack temporaries) in debug AND release
  # alike. Builds that must not abort can define PORTICO_UI_NO_BORROW_CHECK.
  c_static_args         : portico_static_args,
  c_args                : [devtools_cflag, '-DPORTICO_UI_BUILDING=1', '-DPORTICO_UI_DEBUG_BORROWS=1'],
  dependencies          : [gfx_dep, text_dep, m_dep],
  gnu_symbol_visibility : 'hidden',
  soversion             : portico_soname,
  version               : meson.project_version(),
  install               : true,
)

install_headers('include/portico/ui.h', subdir : 'portico')
install_headers(
  'include/portico/ui/patterns.h',
  'include/portico/ui/icon.h',
  'include/portico/ui/motion.h',
  'include/portico/ui/export.h',
  'include/portico/ui/devtools.h',
  subdir : 'portico/ui',
)

ui_dep = declare_dependency(
  link_with           : ui_lib,
  include_directories : ui_inc,
  dependencies        : [gfx_dep, text_dep, m_dep],
  compile_args        : [devtools_cflag],
)

pkg.generate(
  libraries    : [ui_lib, m_dep],
  name         : 'portico-ui',
  filebase     : 'portico-ui',
  description  : 'Window-independent widgets and layout using Optics graphics and text',
  requires     : [gfx_dep, text_dep],
  version      : meson.project_version(),
  extra_cflags : [devtools_cflag],
)
