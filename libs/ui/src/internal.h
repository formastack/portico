/*
 * ui internal header — cross-module private types and `portico_ui__*`
 * symbols. Not installed, not exported. The double-underscore prefix marks
 * any symbol that is internal to the library; the public surface is the
 * `portico_ui_*` prefix in <portico/ui.h>. See docs/dev/project-layout.md.
 */

#ifndef PORTICO_UI_INTERNAL_H
#define PORTICO_UI_INTERNAL_H

#include <math.h>
#include <optics/text.h>
#include <portico/ui.h>
#include <portico/ui/icon.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/*  Tunables                                                          */
/* ------------------------------------------------------------------ */

#define PORTICO_UI_DEFAULT_ARENA_BYTES (1u << 20) /* 1 MiB per-frame arena */
#define PORTICO_UI_TOOLTIP_DELAY 0.5f             /* seconds of continuous hover on one owner */
#define PORTICO_UI_TOOLTIP_OFFSET_X 12.0f
#define PORTICO_UI_TOOLTIP_OFFSET_Y 18.0f
#define PORTICO_UI_TOOLTIP_GAP 6.0f         /* anchor-to-tooltip vertical separation */
#define PORTICO_UI_TOOLTIP_MARGIN 6.0f      /* viewport breathing inset for tooltips */
#define PORTICO_UI_TOOLTIP_MAX_WIDTH 320.0f /* wrapped width ceiling for box.tooltip */
#define PORTICO_UI_ID_STACK_MAX PORTICO_UI_ID_DEPTH_MAX
#define PORTICO_UI_CONTAINER_STACK_MAX PORTICO_UI_CONTAINER_DEPTH_MAX
#define PORTICO_UI_PASTE_MAX (1024u * 1024u) /* clipboard staging (ADR-0036) */
#define PORTICO_UI_TRANSIENT_MAX 8u          /* max simultaneously-open transients (ADR-0060) */
#define PORTICO_UI_STYLE_STACK_MAX PORTICO_UI_STYLE_DEPTH_MAX /* ADR-0061 */
#define PORTICO_UI_CLIP_STACK_MAX PORTICO_UI_CLIP_DEPTH_MAX   /* clip depth */
#define PORTICO_UI_ANNOUNCE_SLOTS 4u                          /* live-region ring (ADR-0191) */
#define PORTICO_UI_FEEDBACK_SLOTS 32u                         /* feedback ring (ADR-0213) */

/* Largest prefix of `s` (length `n`) no longer than `max` bytes that ends on
 * a UTF-8 code point boundary. Every fixed-capacity text copy uses it: a split
 * sequence renders as garbage and is rejected by platform transports (D-Bus
 * strings must be valid UTF-8). */
static inline size_t portico_ui__utf8_prefix(const char *s, size_t n, size_t max) {
    if (n <= max)
        return n;
    size_t k = max;
    while (k > 0 && ((unsigned char)s[k] & 0xC0u) == 0x80u)
        --k;
    return k;
}
#define PORTICO_UI_MODAL_STACK_MAX 4u /* nested modal focus traps (ADR-0039) */
/* Caret blink period: one full on/off cycle, so a 530 ms half-cycle — the
 * cadence X11 blink, Win32, AppKit and GTK converged on (ADR-0151). A host
 * may override it per context with `portico_ui_set_caret_blink`. */
#define PORTICO_UI_CARET_BLINK_PERIOD_S 1.06f

typedef struct portico_ui__icon_registry {
    struct portico_ui__icon_slot *slots;
    uint32_t cap;
} portico_ui__icon_registry;

/* ------------------------------------------------------------------ */
/*  Retained store (ADR-0027)                                         */
/* ------------------------------------------------------------------ */

typedef struct portico_ui_store {
    struct portico_ui_store_slot *slots;
    uint32_t cap; /* power of two */
    uint32_t count;
    /* Live-list endpoints (see store.c): reap iterates these instead of
     * scanning all `cap` slots, keeping the per-frame GC cost O(live)
     * even when the table capacity sits far above the live population
     * (post-spike dwell during the shrink hysteresis window). */
    uint32_t live_head, live_tail;
    /* Frames the load has stayed under the shrink threshold (1/8 of cap).
     * Sustained dwell triggers a halving rehash; see portico_ui__store_reap. */
    uint32_t idle_frames;
    /* Structural change counter (insert, erase, rehash), wrapping. Debug
     * validation runs only when it moved, so a steady frame costs nothing. */
    uint32_t epoch, validated_epoch;
} portico_ui_store;

/* ------------------------------------------------------------------ */
/*  Context (ADR-0024, ADR-0032)                                      */
/* ------------------------------------------------------------------ */

/* Concurrent ghost snapshots (ADR-0078). */
#define PORTICO_UI_GHOST_MAX 16

/* ADR-0085 borrowed-string registry capacity (debug builds). Sized for
 * the densest practical frame (~4k widgets); the ring wraps, weakening
 * the net without misfiring it. */
#define PORTICO_UI_BORROW_SET_MAX 4096

typedef struct portico_ui__icon_mask portico_ui__icon_mask;

typedef struct portico_ui__icon_mask_pool {
    portico_ui__icon_mask *entries; /* cap slots, allocated at portico_ui_create */
    uint32_t cap;
    uint32_t count;
    uint64_t tick;
    optics_gfx_sampler *sampler; /* NEAREST, created on first GPU bake */
} portico_ui__icon_mask_pool;

struct portico_ui {
    optics_gfx_device *device; /* may be NULL (headless) */
    portico_ui_theme theme;
    portico_ui_theme theme_at_begin; /* theme snapshot at portico_ui_begin */
    optics_gfx_color presented_bg;   /* theme.color_bg of the last presented snapshot */
    bool has_presented_bg;
    bool theme_changed_this_frame; /* portico_ui_set_theme mutated theme mid-frame */
    float scale;                   /* device-pixel scale (HiDPI); 1.0 by default */
    float text_scale;              /* user text-scale factor (accessibility);
                                    * multiplies every font-size token when the resolved
                                    * style is built (portico_ui__style_resolve + portico_ui__font_px), so
                                    * glyphs, caret metrics, and every widget height
                                    * derived from a font token scale together. Geometry
                                    * that is a pure px constant (padding, stroke widths,
                                    * icon glyph boxes) stays put. 1.0 = default. Not
                                    * frame-scoped: survives portico_ui_begin (same contract as
                                    * scale/reduced_motion). See portico_ui_set_text_scale. */
    optics_gfx_arena arena;        /* per-frame; reset each portico_ui_begin */
    /* Frame reference ledger (arena-backed; caps are high-water marks that
     * survive the reset so the first push of a frame sizes in one step). */
    struct portico_ui_frame_ref *frame_refs;
    uint32_t frame_ref_count, frame_ref_cap;
    /* ELLIPSIS text commands fitted by portico_ui__text_fit_resolve (arena-backed). */
    struct portico_ui_text_fit *text_fits;
    uint32_t text_fit_count, text_fit_cap;
    /* The focused text edit's viewport scroll basis (ADR-0185): the width and
     * height its scroll was resolved against at build time. Checked against
     * the solved box by portico_ui__text_scroll_resolve; one slot because
     * focus is unique. Cleared with the frame's text fits. */
    struct {
        portico_ui_node *node;
        float w, h;
    } text_scroll;
    optics_text_ctx *text; /* shared text engine (text); never NULL
                            * after create — degrades to mono internally */
    int text_family;       /* portico_ui_text_family for subsequently built widgets;
                            * 0 (DEFAULT) keeps the engine's sans default */
    uint32_t font_epoch;   /* bumped on custom font unregistration to invalidate
                            * retained memo caches and custom-text cmd hashes */
    float opacity;         /* portico_ui_set_opacity context switch; frame-scoped
                            * (reset to 1.0 by portico_ui_begin), stamped per node at
                            * build time. */
    /* portico_ui_clip_begin/end scope, frame-scoped. `clip` is the effective
     * intersection; the stack restores the enclosing scope. `clip_overflow`
     * counts pushes beyond PORTICO_UI_CLIP_STACK_MAX so their matching ends stay
     * balanced instead of popping an unrelated outer scope. */
    optics_gfx_rect clip;
    optics_gfx_rect clip_stack[PORTICO_UI_CLIP_STACK_MAX];
    uint32_t clip_depth;
    uint32_t clip_overflow;

    portico_ui_store store;
    portico_ui__icon_registry icons;       /* per-context vector icon registry */
    portico_ui__icon_mask_pool icon_masks; /* baked coverage masks (ADR-0112); pool
                                            * storage is allocated at portico_ui_create so
                                            * the struct stays fixed-size */
    portico_ui_node *root;
    uint64_t frame;
    bool building;
    uint64_t generation;
    uint64_t last_presented_generation;
    uint64_t identity, next_incarnation;
    portico_ui_scene_snapshot *presented_snapshot;

    portico_ui_input input;            /* copy for the frame */
    uint32_t overflow;                 /* portico_ui_overflow bits this frame */
    uint32_t duplicate_count;          /* sibling id collisions this frame */
    portico_ui_id duplicate_id;        /* first collision's id */
    portico_ui_id duplicate_parent_id; /* first collision's parent */
    /* A wrap row needed more height than the measure pass gave it, so the frame
     * was solved from a stale height. flex.c sets it during arrange and solve.c
     * drains it by re-running measure+arrange before anything paints (see
     * PORTICO_UI_LAYOUT_PASSES). Read and written only inside
     * portico_ui__layout_solve. */
    bool layout_retry;
    bool anim_pending;   /* an eased value is still in transit this
                          * frame; the host should schedule another
                          * frame so the animation can settle even
                          * without further input (see portico_ui_anim_pending) */
    bool reduced_motion; /* accessibility: when set, every eased value
                          * resolves to its target in one frame (see
                          * portico_ui_set_reduced_motion) */

    /* id stack (ADR-0026) */
    portico_ui_id id_stack[PORTICO_UI_ID_STACK_MAX];
    uint32_t id_top; /* count; top = id_stack[id_top-1] */

    /* container stack (layout build) */
    portico_ui_node *cont_stack[PORTICO_UI_CONTAINER_STACK_MAX];
    uint32_t cont_top;

    /* pending modifiers for the next widget */
    float next_flex;
    float next_w, next_h;
    uint32_t next_col_span;
    uint32_t next_row_span;
    int32_t next_grid_col;
    int32_t next_grid_row;
    bool have_next_flex, have_next_size;
    bool have_next_col_span, have_next_row_span, have_next_grid_pos;
    bool next_disabled;
    bool next_error;
    const char *next_placeholder;
    portico_ui_style next_style; /* staged per-call style atoms (portico_ui_box.style) */

    /* style scope stack (ADR-0061): strictly nested, folded bottom-up so
     * the nearest enclosing scope wins per field; reset every portico_ui_begin. */
    portico_ui_style style_stack[PORTICO_UI_STYLE_STACK_MAX];
    uint32_t style_top;

    bool click_hit_focusable; /* mouse pressed inside a focusable widget */

    /* Keep the internal layout identical for library and direct-source tests.
     * Registration code is optional; its diagnostic storage has a fixed slot. */
    const char *borrow_set[PORTICO_UI_BORROW_SET_MAX];
    uint32_t borrow_count;
    uint32_t borrow_head;

    /* interaction state (ADR-0029). There is deliberately no `hot_id`:
     * hover is reported per-widget through portico_ui_response.hovered, and a
     * context-global hovered id had no reader (dead state). */
    portico_ui_id active_id; /* captured (e.g. dragging) */
    portico_ui_id focused_id;
    /* Active navigation scope (ADR-0188). Non-null only between
     * portico_ui_nav_begin and portico_ui_nav_end; typed as void * so the
     * pattern's state struct stays private to patterns/nav.c. */
    void *nav_active;

    /* Style probe for DevTools (ADR-0189/0195): the skin captures the resolved
     * style of exactly one node per frame, the one the host asked about. O(1)
     * memory, no per-node field, nothing when nobody is inspecting. */
    bool inspect_style;
    portico_ui_id inspect_selected;
    bool inspect_captured;
    portico_ui_node_style_info inspect_capture;
#if PORTICO_DEVTOOLS_ENABLED
    /* Borrowed pointer to caller's portico_ui_devtools_state while visual
     * overlays are enabled for this frame; cleared on portico_ui_begin and read
     * inside portico_ui__compile_visuals (after damage calculation) so overlays perturb
     * zero UI damage (ADR-0195). */
    const struct portico_ui_devtools_state *devtools_overlay_state;
    /* Frame-scoped viewport reservation for docked DevTools (ADR-0195):
     * shrinks only the application root layout area while ABS bands and
     * damage clipping continue to use the full display_size. */
    portico_ui_insets root_inset;
    /* Element picker (ADR-0195). DevTools re-arms `devtools_pick_armed` every
     * frame it builds while picking; portico_ui_begin consumes the flag, and a
     * primary press then landing outside DevTools' subtree is taken from the
     * application input (so the picked widget never presses or activates) and
     * handed to DevTools as `devtools_pick_point`. */
    bool devtools_pick_armed;
    bool devtools_pick_pending;
    optics_gfx_point devtools_pick_point;
    portico_ui_id devtools_root_id;
#endif

    /* Live-region announcement ring (ADR-0191). Fixed capacity so the channel
     * never allocates; `announce_head` is the oldest entry. */
    uint8_t announce_count;
    /* portico_ui_damage_rects as resolved by the last portico_ui_end, cached
     * per (generation, last_presented_generation) so callers querying damage
     * right after portico_ui_end reuse the normalized set in O(1) without a
     * second tree walk and O(K^2) normalization. */
    uint32_t last_damage_rects;
    uint64_t damage_cache_generation;
    uint64_t damage_cache_presented_gen;
    uint32_t damage_cache_count;
    bool damage_cache_valid;
    optics_gfx_rect damage_cache_rects[PORTICO_UI_DAMAGE_RECTS_CAPACITY];
    uint8_t announce_head;
    char announce_text[PORTICO_UI_ANNOUNCE_SLOTS][PORTICO_UI_ANNOUNCEMENT_TEXT_MAX];
    uint8_t announce_priority[PORTICO_UI_ANNOUNCE_SLOTS];

    /* Semantic interaction feedback ring (ADR-0213). Fixed capacity so
     * queueing and draining never allocate; `feedback_head` is oldest. */
    uint8_t feedback_head;
    uint8_t feedback_count;
    uint8_t feedback_prior;   /* immutable FIFO prefix from earlier frames */
    bool feedback_suppressed; /* true while building internal chrome (DevTools) */
    portico_ui_feedback_event feedback_ring[PORTICO_UI_FEEDBACK_SLOTS];
    bool focus_visible;           /* keyboard modality (ADR-0058): true when the last
                                   * focus move came from Tab traversal; cleared by a
                                   * pointer press or programmatic portico_ui_set_focus.
                                   * Drives PORTICO_UI_STATE_FOCUS_VISIBLE. */
    portico_ui_id focus_at_begin; /* focus snapshot at portico_ui_begin, for detecting
                                   * mid/post-build focus transitions that need a
                                   * follow-up frame to settle visuals */
    bool focus_visible_at_begin;
    portico_ui_id scroll_hot_id; /* deepest scroll container under cursor */
    uint8_t
        touch_scroll_claimed_axes; /* per-frame X/Y bitmask claimed inner-to-outer on touch down */
    portico_ui_cursor_hint cursor_hint;          /* resolved semantic cursor for the frame */
    portico_ui_cursor_hint cursor_hint_override; /* explicit/drag frame override */
    bool has_cursor_hint_override;
    portico_ui_cursor_policy control_cursor_policy;
    portico_ui_response last_response;
    portico_ui_node *last_node; /* most recently linked node (for portico_ui_a11y) */

    /* Pending assistive-technology activation (ADR-0062): set by
     * portico_ui_a11y_activate, consumed single-shot by portico_ui__interact when the
     * matching node is built (focusable + not disabled), cleared at
     * portico_ui_end if unconsumed. Bypasses pointer occlusion by design. */
    portico_ui_id a11y_activate_id;

    /* Per-frame key-consumption marks (ADR-0029): a widget that eats a key
     * (activation, menu arrow navigation) marks its index so a later
     * central consumer — the transient dismissal pass reading Escape — does
     * not see it. Indexed parallel to ui->input.keys; reset in portico_ui_begin. */
    uint8_t key_consumed[PORTICO_UI_INPUT_MAX_KEYS];
    /* Menu arrow-nav request (ADR-0040): a focused menu row records the
     * desired direction here (the key is consumed at the same time); the
     * menu's end applies the move once every sibling row of the popup has
     * been built — mid-build the sibling links are only partial. */
    int8_t menu_nav;

    /* tab focus order, collected during build (arena) */
    portico_ui_id *tab_order;
    uint32_t tab_count, tab_cap;

    /* clipboard + IME (ADR-0036) */
    portico_ui_clipboard clipboard;
    portico_ui_key_convention key_convention; /* resolved: PC or MAC, never NATIVE */
    portico_ui_dnd_host dnd_host;
    optics_gfx_rect caret_rect;           /* set by the focused text widget */
    portico_ui_text_context text_context; /* set alongside caret_rect (surrounding
                                           * text + content hints for the host IME) */

    /* Caret blink clock (ADR-0151). The blink is a *phase* of the caret,
     * advanced by the frame delta, not a property of "a caret exists".
     * `caret_visible` is the current phase; `caret_presented_visible` is the
     * phase the last *activated* snapshot put on screen, so the change test
     * compares against pixels the user saw rather than against a frame that
     * may have been skipped.
     *
     * `caret_ui_owned` distinguishes the two kinds of caret this context
     * holds, and only one of them is ui's to blink:
     *
     *   - **widget-owned** (`portico_ui__set_caret_rect`, from a text widget): ui
     *     paints this caret in the skin, so ui owns its clock and reports
     *     its flips as damage.
     *   - **host-owned** (`portico_ui_set_caret_rect`, the public API an app uses for
     *     its own editor surface): the app paints the caret with its own clock.
     *     ui holds the rect only to answer `portico_ui_caret_rect` for the IME
     *     platform layer, and must report *no* damage and *no* clock for it —
     *     otherwise two independent clocks would drive one caret, and ui
     *     would manufacture flips the app's painter never made. */
    bool caret_visible;
    bool caret_blink_enabled;
    bool caret_ui_owned;
    float caret_blink_period_s;
    float caret_phase_s;
    bool caret_presented_visible;
    char paste_buf[PORTICO_UI_PASTE_MAX];
    uint32_t paste_len;                 /* 0 = nothing pending */
    portico_ui_id paste_request_target; /* widget awaiting a reply from the host */
    portico_ui_id paste_target;         /* queued payload only, 0 for direct delivery */
    uint64_t paste_frame;               /* ui->frame when the paste payload arrived */

    /* Drag-and-drop state (ADR-0086) */
    struct {
        bool active;
        portico_ui_id source_id;
        optics_gfx_point press_pos;
        char drag_text[PORTICO_UI_PASTE_MAX];
        uint32_t drag_text_len;
        uint32_t drag_actions;
        optics_gfx_rect preview_rect;
    } dnd_source;

    struct {
        char drop_buf[PORTICO_UI_PASTE_MAX];
        uint32_t drop_len;
        optics_gfx_point drop_pos;
        uint64_t drop_frame;
        bool dropped;
    } dnd_drop;

    /* transient open-set (ADR-0060): retained per id; only transient place
     * nodes enter this table. Drives begin gating, is_open queries, and
     * Esc/click-outside dismissal. */
    struct portico_ui_transient_slot {
        portico_ui_id id;
        uint64_t opened_frame; /* dismiss grace: same-frame open ignored */
        bool dismissable;      /* false = Escape/click-outside leave it (modal, ADR-0039) */
    } open_transients[PORTICO_UI_TRANSIENT_MAX];
    uint32_t open_transient_count;

    /* Z-band buckets (ADR-0060): this frame's ABS nodes, collected by one
     * post-arrange tree walk (portico_ui__place_bucket); tree pre-order within
     * each band = registration order. Arena-backed; rebuilt each frame. */
    portico_ui_node **bands[PORTICO_UI_BAND_COUNT];
    uint32_t band_counts[PORTICO_UI_BAND_COUNT];
    uint32_t band_caps[PORTICO_UI_BAND_COUNT];
    /* modal focus trap (ADR-0039). When modal_active, Tab cycling is
     * clamped to [modal_tab_lo, modal_tab_hi) — the tab_order slice
     * recorded during the innermost/topmost PORTICO_UI_BAND_MODAL body. */
    bool modal_active;
    uint32_t modal_tab_lo;
    uint32_t modal_tab_hi;
    uint32_t modal_trap_lo[PORTICO_UI_MODAL_STACK_MAX];
    uint32_t modal_trap_depth;
    uint32_t modal_trap_best_depth;

    /* Only values survive the frame. Store incarnations are unique per context. */
    struct {
        uint64_t owner;
        float elapsed;
        optics_gfx_point cursor;
    } tooltip_dwell;

    /* tooltip (frame-scoped intent realized as a single-tree BAND_TOOLTIP node
     * at portico_ui_end; ADR-0229) */
    struct {
        bool active;
        const char *text;             /* frame arena; valid while `active` */
        portico_ui_node *anchor_node; /* borrowed owner for band and identity */
        bool suppressed;              /* input consumed by widgets must still cancel dwell */
        portico_ui_node *node;        /* realized tooltip container node for this frame */
        float opacity;                /* context opacity stamped when armed */
        bool has_frame_clip;          /* scoped frame clip active when armed */
        optics_gfx_rect frame_clip;
        int text_family; /* text family active when armed */
    } tooltip;

    /* skin overrides (ADR-0059): per-kind replacement emission functions;
     * NULL entries use the built-in default. */
    portico_ui_skin_fn skins[PORTICO_UI_WIDGET_KIND_COUNT];
    /* Userdata-skin overrides (portico_ui_set_skin_userdata). A kind has either
     * a plain skin or a userdata skin — the userdata form wins if both
     * were registered, matching "the most specific registration". */
    portico_ui_skin_userdata_fn skins_userdata[PORTICO_UI_WIDGET_KIND_COUNT];
    void *skins_user[PORTICO_UI_WIDGET_KIND_COUNT];
    /* Host-reserved kinds (>= PORTICO_UI_WIDGET_KIND_USER_BASE, ADR-0073) keyed
     * by offset from the base; the side table keeps the count-sized
     * library arrays untouched. */
#define PORTICO_UI_USER_SKIN_MAX 64
    portico_ui_skin_userdata_fn user_skins_userdata[PORTICO_UI_USER_SKIN_MAX];
    void *user_skins_user[PORTICO_UI_USER_SKIN_MAX];
    portico_ui_skin_fn user_skins[PORTICO_UI_USER_SKIN_MAX];

    /* Ghost snapshots (ADR-0078): deep copies of leaving subtrees' draw
     * commands + geometry, captured at their last live portico_ui_end, kept
     * alive by per-frame portico_ui_set_ghost calls, painted at the host's
     * alpha through the shared command emitter. Bounded: PORTICO_UI_GHOST_MAX
     * entries, PORTICO_UI_GHOST_MAX_FRAMES without a refresh. */
    struct portico_ui_ghost *ghosts[PORTICO_UI_GHOST_MAX];
    uint32_t ghost_count;
    /* Per-frame capture arming (portico_ui_set_ghost on a still-live subtree):
     * cleared at portico_ui_begin, consumed by portico_ui__ghost_capture at portico_ui_end.
     * A pin on an already-captured ghost refreshes it instead (ghost.c). */
    portico_ui_id ghost_pins[PORTICO_UI_GHOST_MAX];
    float ghost_pin_alphas[PORTICO_UI_GHOST_MAX];
    uint32_t ghost_pin_count;
};

/* ================================================================== */
/*  Internal API                                                      */
/* ================================================================== */

/* allocator (persistent store) — honours the device's optics_gfx_allocator,
 * or libc malloc when headless. */
[[nodiscard]] optics_gfx_result portico_ui__arena_init(portico_ui *ui, optics_gfx_arena *arena,
                                                       size_t bytes);
void *portico_ui__alloc(portico_ui *ui, size_t bytes);
void *portico_ui__alloc_by_device(optics_gfx_device *d, size_t bytes);
void portico_ui__free_by_device(optics_gfx_device *d, void *ptr);
void portico_ui__free(portico_ui *ui, void *ptr);

/* overflow (drawlist.c) — the single writer for ui->overflow. Debug builds
 * print a one-shot stderr line per cause: an overflow drops work, and
 * silent degradation hides the bug. */
void portico_ui__flag_overflow(portico_ui *ui, portico_ui_overflow cause);
/* Copy `len` bytes of `s` into the per-frame arena, NUL-terminated, so a
 * caller's transient string survives until replay. On arena exhaustion the
 * frame is marked overflowed and "" is returned; a NULL `s` returns NULL. */
const char *portico_ui__arena_strndup(portico_ui *ui, const char *s, size_t len);

/* identity (id.c) */
uint64_t portico_ui__hash(const void *data, size_t len, uint64_t seed);
portico_ui_id portico_ui__id_top(const portico_ui *ui);
portico_ui_id portico_ui__gen_widget_id(portico_ui *ui,
                                        const char *key); /* key must be non-empty */
portico_ui_id portico_ui__gen_container_id(portico_ui *ui, const char *kind);
portico_ui_id portico_ui__gen_id(portico_ui *ui, const char *explicit_id, const char *name,
                                 const char *kind);
const char *portico_ui__key_label(portico_ui *ui,
                                  const char *key); /* visible prefix of a "##" key */

/* accessibility (a11y/semantics.c) — set a node's semantics for this
 * frame; `name` is truncated at "##" and `name`/`value` are arena-copied
 * so they survive the post-end walk. */
void portico_ui__node_semantics(portico_ui *ui, portico_ui_node *n, portico_ui_role role,
                                const char *name, const char *value, uint32_t flags);
/* Secondary accessible text (AT-SPI Accessible.Description): what a control *is*
 * rather than what it is called — a column's sort direction, for instance. */
void portico_ui__node_describe(portico_ui *ui, portico_ui_node *n, const char *description);

/* Re-publish a node's role and name while KEEPING the state bits the widget has
 * already published. A pattern that wraps a pressable/button (a grid row, a menu
 * item) knows a more specific role, but FOCUSED and DISABLED come from interaction
 * and must survive the retag; replacing them wholesale left a focused row
 * announcing itself as unfocused. */
void portico_ui__node_retag(portico_ui *ui, portico_ui_node *n, portico_ui_role role,
                            const char *name, uint32_t extra_flags);

/* tree (tree.c) */
portico_ui_node *portico_ui__open_container(portico_ui *ui); /* current open container */
/* Scroll the nearest scrolling ancestor of `n` (as linked this frame) the
 * least distance that shows `n`'s presented box whole. Returns false when `n`
 * or that ancestor has not been presented yet, so the caller retries next frame. */
bool portico_ui__scroll_reveal(portico_ui *ui, const portico_ui_node *n);
void portico_ui__link_child(portico_ui *ui, portico_ui_node *n); /* link into open container */
void portico_ui__open_container_push(portico_ui *ui, portico_ui_node *n);
void portico_ui__open_container_pop(portico_ui *ui);

/* descriptor plumbing (tree.c). */
void portico_ui__node_box(portico_ui *ui, portico_ui_node *n, const portico_ui_box *box);
void portico_ui__apply_box(portico_ui *ui, portico_ui_box box); /* stage flex/size/disabled/error */
/* Realize the frame's armed box.tooltip as a single-tree BAND_TOOLTIP node
 * before layout solve (ADR-0229). */
void portico_ui__tooltip_emit(portico_ui *ui);

#ifdef PORTICO_UI_DEBUG_BORROWS
/* ADR-0085: register a caller-borrowed string for this frame. */
void portico_ui__borrow_register(portico_ui *ui, const char *ptr);
/* ADR-0085: assert `ptr` was registered this frame (or is arena-owned).
 * Aborts with a diagnostic on violation; see core/borrow.c. */
void portico_ui__borrow_check(portico_ui *ui, const char *ptr, const char *what);
#endif

/* placement (place/place.c, ADR-0060) — the open-set, band bucketing, and
 * dismissal behind the public portico_ui_place_* API. Transient and persistent
 * placed nodes share the same placement + band machinery; only transients
 * track open state. */
bool portico_ui__place_is_open_id(const portico_ui *ui, portico_ui_id id);

/* One post-arrange tree walk that buckets ABS nodes into ui->bands[] — the
 * single choke point that defines the global emission order (ADR-0060). */
void portico_ui__place_bucket(portico_ui *ui);
void portico_ui__place_dismiss(portico_ui *ui); /* click-outside + Esc (transients only) */

/* Compare theme tokens when a caller changes themes during a frame. */
bool portico_ui__theme_equal(const portico_ui_theme *a, const portico_ui_theme *b);

/* Drop the frame reference ledger (images, display lists) and forget the
 * frame's text fits. Called by portico_ui_begin before the arena rewinds and by
 * portico_ui_release. */
void portico_ui__frame_refs_release(portico_ui *ui);
/* Fit every ELLIPSIS text command of the frame to its solved box (post-layout,
 * pre-damage; ADR-0180). */
void portico_ui__text_fit_resolve(portico_ui *ui);
/* Post-layout: when the focused text edit's solved box differs from the size
 * its viewport scroll was resolved against, request one follow-up frame so the
 * scroll converges on the solved geometry (ADR-0185). */
void portico_ui__text_scroll_resolve(portico_ui *ui);

/* Exponential ease toward `target`. Pass the `ui` so a value still in transit
 * marks the frame as animating (`ui->anim_pending`): an input-driven host can
 * then schedule the next frame and let the animation settle instead of
 * freezing mid-fade when input stops. `ui` may be NULL (e.g. tests). Under
 * reduced motion the value resolves to `target` immediately.
 *
 * The value must be **terminal**: within one epsilon of the target it snaps
 * there rather than continuing to approach. A pure exponential ease only
 * arrives at infinity, and the last float ulps are indistinguishable from an
 * animation to every consumer downstream —
 *
 *   * a node's change detection compares `hover_t` against `last_hover_t`, so
 *     a value that still moves by 1e-7 marks the node changed, bumps its
 *     visual revision, and emits damage on every frame, forever;
 *   * `chrome_damaged` then keeps the pacer's active cadence alive;
 *   * the backend therefore stays subscribed to the display pulse train and
 *     commits a bufferless buffer at the panel rate for the rest of the
 *     session, with no pixel ever different.
 *
 * Measured before this snap existed: a static window with the pointer
 * untouched held the client at ~70 wakeups/second and the compositor's
 * `Render/3D` near its animated baseline, because a hover fade that had
 * visually finished never stopped "changing". Snapping within the same epsilon
 * that already defines "arrived" makes a settled value exactly equal to its
 * target, so the next frame's comparison finds no change and quiescence is
 * reachable. */
static inline float portico_ui__approach(portico_ui *ui, float cur, float target, float dt,
                                         float rate) {
    /* Arrived is arrived: the threshold is shared with the `anim_pending` test
     * below so the two can never disagree about whether motion is over. */
    const float PORTICO_UI_ARRIVE_EPS = 0.0015f;
    const bool reduced = ui && ui->reduced_motion;
    float next = portico_ui_motion_approach(cur, target, rate, dt, reduced);
    if (fabsf(next - target) <= PORTICO_UI_ARRIVE_EPS)
        next = target;
    if (ui && next != target) {
        ui->anim_pending = true;
    }
    return next;
}

#if PORTICO_DEVTOOLS_ENABLED
void portico_ui__devtools_encode_overlay(const portico_ui *ui,
                                         const struct portico_ui_devtools_state *state,
                                         optics_gfx_encoder *enc);
#endif

bool portico_ui__filter_matches(const char *label, const char *query);

#endif /* PORTICO_UI_INTERNAL_H */
