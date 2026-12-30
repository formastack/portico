# API Reference

The [symbol index](symbols.md) lists exported entry points. Use
`pkg-config --cflags --libs portico` with `<portico/portico.h>` for the
configured modules, or link a single component such as `portico-window`.
Window is always present. The other headers follow the build configuration.

## Version checks

Each library's `*_version_check(major, minor, patch)` requires an exact
match with the loaded library. Pass the corresponding header constants.
For a minimum feature version compare the packed `*_version_number()`
separately. Rebuild clients on every pre-1.0 upgrade. The graphics
packages require the exact Optics version recorded in their pkg-config
metadata, independently of the Portico version.

## Headers

| Header | Availability | Contents |
|---|---|---|
| `<portico/ui.h>` | Iff `PORTICO_HAVE_UI` | Immediate-mode UI, layout, widget, introspection, and snapshot surface. |
| `<portico/ui/motion.h>` | Iff `PORTICO_HAVE_UI` | Header-only closed-form spring, easing, and hysteresis vocabulary (included by `<portico/ui.h>`; standalone-includable). |
| `<portico/ui/devtools.h>` | Iff `PORTICO_HAVE_UI` | Compile-time-gated runtime DevTools drawer (Elements, Rendering, Frame, Input & A11y), zero-damage visual overlays, and versioned host metrics contract (ADR-0195). See [Inspect and Debug a UI](../how-to/inspect-ui.md). |
| `<portico/window.h>` | With window | Native window shell, event pump and desktop integration. |
| `<portico/window/android.h>` | Android with window | Bind the NDK glue thread to the [NativeActivity loop](../how-to/run-on-android.md). |
| `<portico/window/headless.h>` | With window | Portable headless window session (`portico_window_headless_*`) for input injection, deterministic stepping and accessibility. |
| `<portico/window/presentation.h>` | With window | Optional asynchronous presenter contract. |
| `<portico/render.h>` | `PORTICO_HAVE_RENDER` | Optics device lifecycle and canvas submission. |
| `<portico/render/headless.h>` | `PORTICO_HAVE_RENDER` | CPU or GPU rendering, event injection and pixel readback. |
| `<portico/audio.h>` | `PORTICO_HAVE_AUDIO` | Bounded interleaved PCM output. |
| `<portico/gamepad.h>` | `PORTICO_HAVE_GAMEPAD` | Controller polling, buttons and axes. |
| `<portico/app.h>` | Iff `PORTICO_HAVE_APP` | Application shell joining `window` and `ui`, including `portico_app_headless_*` headless sessions. |

## Resource lifecycle

### Application activity

`portico_window_run`, `portico_render_run` and `portico_app_run` deliver
`PORTICO_WINDOW_EVENT_RESUMED` and `PORTICO_WINDOW_EVENT_PAUSED` to
`on_event` in sequence on the window thread. Both events are observe-only.
The Rust window runner routes this pair to `Handler::lifecycle` once.
With the Rust app builder, use `window::event::lifecycle(event)` in
`on_event`. A focus change alone leaves the activity state unchanged.

Desktop hosts emit one pair during a successful run. Android can pause
and resume many times and can replace a surface independently. Use these
events for application policy such as suspending playback. Use attach and
detach for resources tied to a native surface. A resume may precede the
first surface. Headless tests can inject either event explicitly.

### Input between frames

On Android, Win32 and Wayland a native `frame` callback without a UI frame consumer
receives accumulated input on the next paint. Waiting for a display grant
or a timer leaves the input pending. The snapshot has fixed capacity.
Use `on_event` for ordered individual events and copy borrowed text before
returning. A UI frame consumer can process input even on a skipped paint.

Use logical coordinates for layout and pointer events. The native surface
contains the actual client extent in device pixels. On Win32 a DPI change
can change the mapping even when the window rectangle stays the same.

The C callback may rewrite ordinary input. Close, resize, scale, focus,
pause and resume are observe-only, including in headless sessions.
Headless paste requests capture the current clipboard and deliver the
latest request between frames.

On Wayland each window can run up to 16 simultaneous clipboard and drag
transfers. Reads above 1 MiB, timed-out reads and failed reads deliver no
partial payload. Closing the window cancels and joins the workers. A
custom drag source's `provide_data` callback owns the supplied file
descriptor and must close it even on failure.

### Drag and drop

Start a drag during a primary pointer or touch grab on Wayland. Supply
a nonempty `portico_window_dnd_source.actions` mask with at least one
supported final action. All desktop sources support COPY and MOVE. Win32
and Cocoa also map LINK. Wayland needs data device manager version 3 and
can offer ASK alongside a final operation. Static text must be nonempty
UTF-8 without embedded NULs. Wayland also supports a data provider.

A zero return from `portico_window_dnd_start` means the session started.
Keep callback state alive until completion or teardown. Win32 can complete
synchronously. Only a `finished` callback with MOVE authorizes removing
the original data. A UI source delegates initiation to the host and has
no completion callback. Use the window API directly for move handling.

Register `portico_window_ui_host.drop` for incoming text and file data.
Desktop targets request COPY. Only clipboard replies go to `paste`.
In UI, include `PORTICO_UI_DND_ACTION_COPY` in `accepted_actions`.
`out_info.action` reports COPY on a delivered drop and NONE otherwise.
The UI stages one payload of at most 1 MiB. To copy the full text, query
`portico_ui_take_drop` with an empty options descriptor, allocate the
returned length plus one byte for the NUL, then call again with that
buffer. A smaller destination consumes the payload after copying a UTF-8
prefix.

### Headless readback

Call `portico_render_headless_read_pixels` after a successful presentation.
A skipped step preserves the previous frame. Before the first presentation
or after a failed step, readback returns `OPTICS_GFX_ERROR_INVALID_STATE`.
Retry the step before reading again.

### Presenting a larger buffer

With `<portico/window/presentation.h>`, leave
`portico_window_presenter.crop_to_surface` zero for exact sizing. To reuse
storage, set it to true and check `ticket.crop_to_surface` on **every**
publication. The host grants permission per frame. Currently only a
Wayland window with a viewport can grant it, outside maximized and
fullscreen states.

When granted, render the requested `ticket.surface.width` by
`ticket.surface.height` device pixels starting at the upper left. Both
buffer axes must cover this region. Repaint it fully on a forced frame.
Use the ticket's logical dimensions and scale for layout. Always pass
the actual attached buffer width and height to `commit.begin`. The host
sets the crop and destination before the commit and clears the crop when
returning to an exact buffer. Input coordinates stay in logical pixels.

Portico Render manages this automatically for cleared canvas frames.
A `prepare` callback or `no_clear` keeps the exact requested extent.
On a fractional viewport, Render keeps an axis exact when converting
logical units to pixels requires rounding. This preserves sampling
precision on that axis. The other axis can still reuse extra space.
Frame capture reads only the displayed region.

### ui frame references

ui calls that embed a host gfx object in the frame's draw commands take
**their own reference** for as long as those commands live (ADR-0181):
from the call until the next `portico_ui_begin`, or `portico_ui_release`.
That span covers `portico_ui_end` and the `portico_ui_snapshot_create` that
compiles the frame; the compiled snapshot then holds its own references.
The caller may drop its reference as soon as the call returns.

| Call                                         | Retained for the frame |
|----------------------------------------------|------------------------|
| `portico_ui_viewport(ui, &{.list = ...})`     | `list`                 |
| `portico_ui_image(ui, &{.image = ...})`       | `image`                |
| `portico_ui_button(ui, &{.image = ...})`      | `image`                |

Strings take the same frame lifetime by copy rather than by reference:
widget text and `portico_ui_set_text_context`'s UTF-8 slice are copied into
the per-frame arena. On arena exhaustion the copy is dropped (the frame
raises `PORTICO_UI_OVERFLOW_ARENA` in `portico_ui_stats.overflow`) and is never
handed on truncated.

The references live in an arena-backed ledger, so a steady-state frame
retains and releases them without touching the heap
(`libs/ui/tests/test_zero_alloc.c`).

## ui composition contracts

- **Widget identity** (ADR-0203): an id comes from the explicit `box.id`, else
  from the label of an interactive widget (button, checkbox, slider,
  selectable), else from the widget's position among its siblings. Content —
  labels, separators, icons, images, id-less fields — is positional, so equal
  text and label-less siblings never collide. Two siblings collide only when
  they share an explicit id or an interactive label; the later one is dropped
  and reported. `portico_ui_current_id(ui, "")` is 0: an empty key names nothing.
- **`"##key"` suffixes** (ADR-0203): only a keyed widget's label is reduced to
  its visible prefix; all other text — labels, Markdown headings, code — is
  drawn, measured and announced literally.
- **Frame diagnostics** (ADR-0203): `portico_ui_get_stats` reports
  `overflow` (`portico_ui_overflow` bits: `ARENA`, `MEMORY`, `ID_STACK`,
  `CONTAINER_STACK`, `STYLE_STACK`, `CLIP_STACK`; depth limits
  `PORTICO_UI_*_DEPTH_MAX`) and the first sibling collision
  (`duplicate_count`, `duplicate_id`, `duplicate_parent_id`). Only `ARENA`
  makes a frame unpresentable. Rust: `Ui::stats()`.
- **Placed and pressable containers** (ADR-0203): `portico_ui_place_opts` and
  `portico_ui_pressable_opts` carry one box, `layout.box` (identity, size,
  style). Place ids are ordinary scoped ids: call `portico_ui_place_open` /
  `close` / `toggle` / `is_open` in the same id scope as `portico_ui_place_begin`.
- **Main-axis alignment**: `portico_ui_layout_opts.align` distributes children
  along the main axis (`START` packs first, `CENTER`, `END`); `cross` aligns
  them across it. Rust: `FlexBuilder::align`, `FlexBuilder::cross`.
- **Scroll anchoring** (ADR-0203): `portico_ui_scroll_opts.anchor =
  PORTICO_UI_SCROLL_ANCHOR_END` keeps a view resting at the end on the end as
  content changes size; a user move detaches it and returning to the end
  re-attaches. A new area starts at the end. Rust: `ScrollBuilder::anchor`,
  `Frame::{scroll_offset, scroll_to}`.
- **Styled text** (ADR-0204): `portico_ui_label_opts.spans` partitions the text
  into `portico_ui_text_span`s (`size`, `weight`, `color`, `background`,
  `family`, `italic`, `underline`, `strikethrough`, `interactive`; zero
  inherits). The label lays out through the paragraph engine, wraps, reflows
  automatically to container width, aligns as one paragraph, and draws each run
  as its own slice; invalid spans are ignored. `interactive` spans provide
  zero-allocation hover/click hit-testing via `out_hovered_span` /
  `out_clicked_span`, hover underline, and `PORTICO_UI_CURSOR_POINTER`.
  `line_gap` configures extra inter-line leading (`LabelBuilder::line_gap`).
  `optics_text_paragraph_opts.spans` is the engine contract: runs in visual
  order with `span`, `x` and baseline-aligning `y`; `line_gap` adds leading
  without fixing the line height. Rust: `Frame::rich_text(&[TextSpan])`,
  `LabelBuilder::show_spans` (`SpanHit`).
- **Caret geometry**. `optics_text_caret_cells` copies shaping clusters in
  visual order. Each cell has a logical half-open UTF-8 range and two directed
  edges. A right-to-left cell has its leading edge on the right. Adjacent cells
  share the middle of automatic spacing. Typed spaces remain separate cells.
  C queries operate on these clusters. Rust `Text` queries use extended
  grapheme boundaries, dividing a ligature evenly among its graphemes and
  suppressing interior stops in emoji split across fallback fonts. At a
  directional join the following logical cell supplies the preferred edge.
- **Caret ink**. Use `optics_text_caret_ink` or Rust `Text::caret_ink` to
  position a painted stroke. Pass the complete shaped run, a byte boundary,
  its style and the logical x used for drawing. Match the context scale to
  the destination. The optional edges are in the same coordinates as x,
  before canvas transforms. The left mask ends at the first excluded column
  and the right mask starts at its first covered column. The masks may
  overlap. Blanks, absent neighbours and interior cluster positions supply
  no edge. Keep using insertion positions for navigation, hits and IME.
- **Document spacing**. Call `optics_text_set_spacing_policy` or Rust
  `Text::set_spacing_policy` before layout. The default policy has zero
  Latin and CJK tracking and a quarter em between CJK and other scripts.
  The built-in mono family always keeps these defaults. Values are in em,
  from zero to one inclusive. One invalid field rejects the whole update.
  C callers can restore defaults with `nullptr`, Rust callers with
  `SpacingPolicy::default()`. A zeroed policy disables all three gaps.
  Letter tracking applies between adjacent shaped clusters of the same
  letter class. The shaper retains kerning and ligatures. In proportional
  text the adjacent base characters determine mixed spacing. Decimal digits
  take that gap beside CJK, and CJK punctuation can carry it to following
  letters. Mono retains script-run spacing. Typed spaces suppress automatic gaps. Rebuild retained geometry after a policy change.
  For separately laid out fragments, pass the paragraph size and both
  adjoining families to `optics_text_spacing` or `Text::spacing`. Include the
  line prefix for script context. The result is in logical pixels. Paragraph
  layout already accounts for span boundaries.
- **Custom font families and fallback chains** ([ADR-0208](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0208-custom-font-family-registration.md),
  [ADR-0228](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0228-custom-font-fallback-chains-and-unregistration.md)):
  `optics_text_register_font_family` / `optics_text_unregister_font_family` and
  `portico_ui_register_font_family` / `portico_ui_unregister_font_family` register
  generational custom families from caller-supplied font bytes with ordered
  fallback chains (pointing to built-in generics or another live custom family).
  Rust: `Text::register_font_family`, `Ui::register_font_family`,
  `unregister_font_family`.
- **Unified single-tree tooltips and placement physics** ([ADR-0229](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0229-unified-single-tree-tooltips-and-placement-physics.md)):
  `portico_ui_box.tooltip` populates `semantics.description` when unset and
  waits for 500 ms of continuous hover on the same widget before displaying
  a hint. The pointer at reveal supplies a fixed anchor, offset 12 logical
  pixels right and 18 down. Input-driven hosts should keep building while
  `portico_ui_anim_pending` holds. Waiting alone causes no repaint.
  Explicit `PlaceOpts::tooltip(rect)` overlays retain caller-controlled
  timing and rectangle placement. See [ADR-0233](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0233-pointer-tooltip-dwell.md).
  The automatic hint appears at `portico_ui_end` as a pinned `PORTICO_UI_BAND_TOOLTIP` container
  (promoting above higher owner bands such as `PORTICO_UI_BAND_NOTIFY`), with
  automatic wrapping, vertical flip on bottom overflow, and viewport margin
  clamping. `PORTICO_UI_PLACE_TOOLTIP` and `PORTICO_UI_PLACE_BACKDROP` resolve in
  the placement solver, and `BAND_TOOLTIP` / `PLACE_TOOLTIP` default to
  hit-transparent unless `interactive = true`. Rust: `PlaceOpts::tooltip`.
- **Pointer modality and direct touch scroll** ([ADR-0230](https://github.com/formastack/optics/blob/574a5c7b81741469616a08570c0f8fc5b3ff444b/docs/adr/0230-touch-modality-scroll-physics-and-android-host-integration.md)):
  `portico_window_pointer_kind` / `portico_ui_pointer_kind` (`MOUSE`, `TOUCH`,
  `PEN`; Rust `PointerKind`) lets widgets suppress hover visuals, hover
  feedback, link-span hover cursors, and hover tooltips on touch input while
  preserving press/click/focus. `portico_ui_scroll_begin` / `end` supports
  direct touch drag with 8 logical px dominant-axis touch-slop disambiguation,
  inner-to-outer nested axis claiming, and exponential momentum fling (disabled
  under `reduced_motion`, zero steady-state allocations).
- **Motion**: `portico_ui_spring_critically_damped(stiffness)` constructs a
  spring configuration with damping ratio `1`, and `portico_ui_ease_out_quint(t)`
  evaluates quintic ease-out with `t` clamped to `[0, 1]`.
- **Per-edge padding** (ADR-0180): `portico_ui_layout_opts.padding` and
  `portico_ui_grid_opts.padding` are `portico_ui_insets` (`top`, `right`,
  `bottom`, `left`), built with `portico_ui_insets_all`, `portico_ui_insets_xy`
  or `portico_ui_insets_trbl`. Negative and non-finite edges are treated as 0.
- **Selective borders and shadows** (ADR-0180): `border_edges` is an
  `portico_ui_edge` bitmask (0 = all edges). `shadow` paints an analytic
  Gaussian shadow outside the box silhouette and is disabled when `blur <= 0`
  or the colour's alpha is 0. Damage bounds are shifted by the shadow offset
  and expanded by three standard deviations, positive spread, and the
  antialiasing margin.
- **Ellipsis** (ADR-0180): `PORTICO_UI_TEXT_OVERFLOW_ELLIPSIS` on labels,
  buttons (`portico_ui_button_opts.overflow`, Rust `ButtonBuilder::ellipsis`),
  and selectables (and on `portico_ui_skin_text_opts.overflow` for custom skins) is
  fitted **after layout**, against the solved node width minus the run's
  insets. A run a flex parent shrinks is truncated in the same frame and
  restored in the same frame when its box grows back. It applies to single-line
  text; a wrapping label wraps instead.
- **Text containment** (ADR-0185): a measured text run never paints past the
  extent damage reports for it. Under `PORTICO_UI_TEXT_OVERFLOW_CLIP` an
  over-long run is cut at its box's edge; a run that fits takes no clip.
- **Text-edit viewport** (ADR-0185): `portico_ui_textedit` scrolls its content
  so the caret stays inside the solved box inset by the text padding, and its
  default skin clips the scrolled content to that viewport. An unfocused field
  rests at its origin by default. Set `rest_at_end` to show the tail of an
  overflowing single-line value. A positive finite `trailing_inset` reserves
  extra logical pixels on the right of a single-line field for a host-drawn
  accessory. Skin payload geometry (`edit_text_x`, `lines`,
  `sel_rects`, `caret`, preedit marks) is already scroll-offset and may lie
  outside the box; `portico_ui_widget_content.edit_inset` is the viewport as a
  four-sided inset (ADR-0196 — it is asymmetric once the field carries a leading
  adornment), and a skin clips to exactly that rect:
  `CLIP_PUSH rel = {left, top, box.w - left - right, box.h - top - bottom}`.
  Viewport and clip are the same rectangle, so the caret can never scroll into
  a strip the clip removes.
- **IME composition** previews replacement of the current selection while
  surrounding text and selection offsets remain in committed UTF-8 bytes.
  On Wayland, set a stable, distinct `field_id` for each editor and keep
  `selection_anchor` equal to `cursor` for an empty selection. The window
  sends at most 4,000 bytes around the selection to text-input-v3, rebasing
  both endpoints. When the selection alone exceeds that limit, the session
  omits surrounding text until the entire selection fits again. The editor
  keeps its complete value. A change of field ends the previous session.
  Custom skins iterate `preedit_marks[0..preedit_mark_count)` in order during
  emission. Each `portico_ui_preedit_mark` (Rust `PreeditMark`) carries a
  scrolled `rect` and an `active_clause` flag. A logical range may occupy
  several visual intervals. A break alone can produce no visible marks
  while `has_preedit` remains true.
- **Editing history** follows the contents of the caller's UTF-8 buffer.
  Replacing the value between frames invalidates undo and redo, even when
  the byte length stays the same.
- **Password fields** use single-line editing and draw one bullet per code
  point. Set `reveal_password` only on frames that should draw the actual
  text. Revealed text can appear in rendered output and captures. In both
  modes the widget omits the value from accessibility and IME surrounding
  text, disables copy, cut and history, and accepts paste.
- **A field is one widget** (ADR-0196): `portico_ui_textedit`'s well, radius,
  hover wash, focus ring, text viewport and leading adornment are the widget's
  own. Set `box.style.bg` to paint a specific surface (alpha 0 = none), set
  `PORTICO_UI_STYLE_CORNER_RADIUS` for a shape (a radius at or past half the
  height is a pill), and use `leading_icon`/`leading_icon_size` for a glyph in
  the field's chrome — the widget reserves the glyph plus `gap` out of the text
  viewport, so caret, selection, scroll, hit-testing and IME geometry start
  after it. `content.icon_origin` is where the skin draws it. The concentric
  inset that keeps text off a corner arc is computed from the arc
  (`r - sqrt(r² - (r - pad)²)`), never estimated from the radius.
- **Themes are literal palettes** (ADR-0196). `portico_ui_create` copies
  `*desc.theme` during the call. A null pointer selects the default theme.
  A supplied palette and later calls to `portico_ui_set_theme` preserve every
  color, including alpha zero. Start from `portico_ui_theme_default()` or
  `portico_ui_theme_dark()` to override selected colors. Geometry tokens
  retain their documented defaults.
- **Well surfaces** (ADR-0196): a field, checkbox or radio rests on
  `color_surface_sunken` unless it carries an explicit `bg` atom, in which case
  that atom decides, verbatim. Hover is a wash composited *over* the resting
  surface, and a transparent base derives no hover/pressed colour.
- **Tab titles** (ADR-0185): `portico_ui_tab_strip` ellipsizes titles and, for
  closable tabs, always reserves the close button's slot.
- **Viewports** (ADR-0181): `portico_ui_viewport` draws a display list
  translated to the viewport origin and clipped to the viewport rect, which is
  also its damage extent. A non-zero `revision` identifies the content (equal
  revisions on consecutive frames promise identical pixels); 0 identifies it by
  list identity.
- **Wrap rows** (ADR-0105): a wrap row's height is its line count, so it needs a
  break width. That is `box.width`, else `box.max_width`, else the width the row
  is stretched to by its parent. Because a bottom-up measure pass has no width
  yet, the solver re-runs measure+arrange within the frame until no wrap row
  needs more height than it was given: the height settles before anything paints,
  and the row's siblings are placed below all of its lines, never on top of them.
  A wrap row whose width nothing bounds is one line, like a shrink-to-fit box.
- **Tree rows** (ADR-0035): `portico_ui_tree_view` rows are keyed on
  `portico_ui_tree_item.id` when it is non-zero, so hover, focus and the keyboard
  cursor stay on the same item when a subtree collapses or the caller rebuilds
  its pre-order array. An item with `id == 0` falls back to its array position.
  Assistive technology sees a `TREE` container (named by
  `portico_ui_tree_opts.label`) owning `TREEITEM` rows with `SELECTED`/`EXPANDED`.
- **Accessibility roles** (ADR-0035): every non-decorative `portico_ui_role`
  has a producer, so a role in the header always means some widget publishes it:
  `portico_ui_datagrid` is a `TABLE` of content-named `ROW`s under
  `COLUMN_HEADER`s, `portico_ui_popup_menu` and the combobox list are `MENU`s of
  `MENUITEM`s, the combobox trigger is a `DISCLOSURE` carrying `EXPANDED`,
  `portico_ui_palette` is a `DIALOG`, and `portico_ui_tree_view` is a `TREE` of
  `TREEITEM`s. Composite widgets are one Tab stop: items that arrow keys reach
  (tree rows, grid rows and headers, menu items, list rows) set
  `skip_tab` (`portico_ui_pressable_opts` / `portico_ui_button_opts`), which leaves
  them out of the frame's tab order rather than appending and removing them.
- **Accessible descriptions** (ADR-0035): semantics carry a `description` next to
  the name — what a control *is* rather than what it is called. A sortable
  column header puts its sort order there ("sorted ascending"), because the arrow
  it draws is pixels. It reaches AT-SPI as `Accessible.Description`, UI Automation
  as `HelpText`, and AppKit as `AXHelp`.
- **Accessibility transports** (ADR-0191): one bridge per platform over one
  vocabulary — AT-SPI on Linux, UI Automation on Windows (`WM_GETOBJECT` →
  `UiaReturnRawElementProvider`), NSAccessibility on macOS, and the virtual
  accessibility node provider on Android (`PorticoActivity`). Role → affordance,
  role → UIA control type and role → AX role all live in one table
  (`libs/window/src/a11y/a11y_util.c`) that is unit-tested on every platform, so a new
  role fails the test suite, not one backend. `portico_window_ui_host.a11y_focus`
  moves focus and `a11y_activate` activates; a transport must never use the second
  for the first.
- **Overlay query**: `portico_ui_has_open_overlay` is true while any transient
  placement (menu, dropdown, modal) is open, so a host can route keys such as
  Escape before its own editing surface sees them.
- **Images (`portico_ui_image`)**: supports intrinsic and aspect-ratio-preserving
  sizing (unset dimensions use the texture's size; setting one axis preserves
  aspect ratio), aspect-ratio fitting via `portico_ui_image_fit`
  (`PORTICO_UI_IMAGE_FILL`, `PORTICO_UI_IMAGE_CONTAIN`, `PORTICO_UI_IMAGE_COVER`),
  and opt-in rounded clipping when `PORTICO_UI_STYLE_CORNER_RADIUS` is set
  explicitly (a radius of `min(w, h) / 2` draws a circle or pill). The theme's
  control radius never rounds existing textures implicitly. Rust: safe
  `Frame::picture` (`ImageBuilder`, `ImageFit`) and raw `Frame::image_rounded`.
- **Column pressables**: `portico_ui_pressable_opts.axis` is the container's
  main axis. Zero (`PORTICO_UI_ROW`) keeps the historical row;
  `PORTICO_UI_COLUMN` stacks children vertically so an interactive card does not
  have to nest a column inside a row. `portico_ui_pressable_end` closes either.
- **Semantic interaction feedback** (ADR-0213): built-in widgets and custom
  controls emit bounded, zero-alloc interaction feedback events via
  `portico_ui_emit_feedback` (`portico_ui_feedback_kind`, `portico_ui_feedback_event`).
  Hosts drain the ring with `portico_ui_take_feedback` or receive events directly
  through `portico_app_opts.feedback` (Rust: `FeedbackEvent`, `Ui::take_feedback`,
  `AppBuilder::on_feedback`, `HeadlessAppBuilder::on_feedback`). Pending count is
  exposed on `portico_ui_stats.pending_feedback`. The ring holds 32 events and
  drops the oldest on overflow. Widget updates and role resolution only
  modify events queued in the current frame.

### Popup menus

Open the menu with `portico_ui_place_open` and call `portico_ui_popup_menu`
each frame in the same ID scope. Keep the item order stable while open.
A zero `root_count` displays the entire array as a flat menu.

For a submenu, set `root_count` to the number of leading root items. Each
branch references a contiguous range after its entire level. For example,
with two root rows and three children, set `item_count = 5`, `root_count = 2`,
and set the branch's `child_start = 2` and `child_count = 3`. Rust uses
`PopupMenu::root_count(2)` and `MenuItem::submenu(2..5)`. The root counts
toward the limit of 16 levels.

Activation returns the leaf's index in the full array. The last child in
this example returns 4. No activation returns -1 in C or `None` in Rust.
Set `keep_open` on a leaf for repeated actions. The `checked` flag exposes
accessibility state. Supply an icon for a visible check mark.

## Application appearance

`portico_app_prefers_dark()` reports the colour scheme the running application
actually resolves to: true when `portico_app_opts.dark` forced dark, otherwise
the live desktop preference (a host that reports no preference reads as dark).
It is a field read — safe to poll every frame — and reports the system default
when no application loop is active. A host that paints its own palette reads it
instead of running a second colour-scheme watcher; `portico_app_opts.dark` still
decides the scheme the UI theme is built from.

## Window frame ownership

Read `portico_window_get_state()` or Rust `window_state()` on the event-loop
thread. The snapshot reports the applied decoration owner, maximized,
fullscreen, activated and resizing flags, and available minimize and
maximize controls. A request can be declined. Outside a native run the
snapshot is empty.

Rust includes the applied frame hints in the same snapshot. C callers
can read `portico_window_get_frame_hints()` alongside the original state
without changing its ABI. Both update at the same surface configure.

On Wayland, a host may receive a new owner or control set at the same
size. Read the snapshot on each build before deciding to skip rendering.
See [window decorations](../how-to/window-decorations.md) for control
visibility and interactive move and resize requests.

## Host wake scheduling

`portico_window_schedule_wake_ms(delay_ms)` (ADR-0178) arms a one-shot wake of
the event loop no later than `delay_ms` from now, for demand-driven hosts that
quiesce to 0% CPU but own a deadline (a caret blink, a debounced autosave).
Several requests keep the earliest deadline, a zero delay is raised to 1 ms so
the loop never polls without blocking, and the wake runs exactly one build
before the deadline is cleared. The call is thread-affine to
`portico_window_run` and is a no-op outside an active loop. The same merge,
clamp and consume rules apply on Wayland, Win32, Cocoa and Android
(`libs/window/src/frame/display_pacer.h`).

## Headless sessions

`<portico/window/headless.h>` (`portico_window_headless_*`) and `<portico/app.h>`
(`portico_app_headless_*`) run the production `portico_window_ui_host`, ADR-0107
pre-fold event seam, ADR-0127 host display-list recording, and ADR-0205 damage
ledger without an OS window or display server:

- **Single-descriptor entry points**: `portico_window_headless_create(const portico_window_headless_desc *, ...)`
  and `portico_app_headless_create(const portico_app_headless_opts *, ...)` open
  either a deterministic CPU canvas (`gpu = false`, zero Vulkan dependency) or a
  headless Vulkan offscreen surface (`gpu = true`).
- **Deterministic stepping & inspection**: callers push platform-neutral
  `portico_window_event` payloads with `portico_window_headless_push_event()`,
  advance frames with `portico_window_headless_step()` / `portico_app_headless_step()`,
  read back tightly-packed RGBA8 pixels via `portico_window_headless_read_pixels()`,
  and query or drive semantic widgets via `portico_window_headless_a11y_walk()`,
  `portico_window_headless_a11y_activate()`, and `portico_window_headless_a11y_focus()`.
- **Thread-local isolation**: active headless app/window hooks
  (`portico_app_quit`, `portico_app_prefers_dark`, `portico_app_get_geometry`,
  `portico_app_post`) bind per thread so independent headless sessions can run
  concurrently without cross-talk.
- **Rust**: `portico_app::HeadlessApp`, `portico_app::HeadlessConfig`,
  `portico_app::StartHost::try_optics_gfx_device`, and
  `portico_ui::Snapshot::accessibility_nodes`.

### Descriptor ABI policy

Source compatibility and binary compatibility are governed
differently:

| Version transition           | Source compat              | Binary compat              |
|------------------------------|----------------------------|----------------------------|
| Any pre-1.0 release (`0.x.y → 0.x.z`) | May break; called out in release notes | May break; **rebuild required** |
| Minor post-1.0 (`1.N → 1.N+1`)| Yes                        | Yes — new fields only via `next`-chained extension structs; base layouts are frozen at 1.0 |
| Major (`N.0 → N+1.0`)        | May break                  | May break                  |

Before 1.0 the SONAME carries the **full version string**, such as
`libportico_ui.so.0.0.138`. A patch update can change descriptor layouts.
Rebuild consumers and generated bindings against matching headers and
libraries whenever you upgrade. Use complete, current `portico_ui_desc`,
`portico_ui_input` and `portico_ui_theme` values. Initialize the descriptor
and input with `{}` or designated fields. The following palette can go
out of scope as soon as `portico_ui_create` returns.

```c
portico_ui_theme palette = portico_ui_theme_dark();
palette.color_surface_sunken = 0;
portico_ui_desc desc = {.theme = &palette};
portico_ui *ui = nullptr;
optics_gfx_result result = portico_ui_create(&desc, &ui);
```

## Library versioning

Portico checks the version of each Optics dependency during configuration.
The window, UI and app libraries expose matching `PORTICO_<MOD>_VERSION_*`
and `portico_<mod>_version*` accessors. Check the [threading rules](thread-safety.md)
before accessing a window or UI context from another thread.
