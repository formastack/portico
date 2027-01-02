/* Context lifetime, persistent settings and public inspection (ADR-0024). */
#include "../../../version.h"
#include "../internal.h"
#include "../render/ghost.h"
#include "../render/icon_mask.h"
#include "../render/icon_registry.h"
#include "../store/store.h"
#include "context_alloc.h"
#include <optics/gfx/observe.h>
#include <stdatomic.h>

PORTICO_DEFINE_VERSION(portico_ui, PORTICO_UI)

/* The platform's own text-editing convention (ADR-0202). The one place ui
 * looks at the platform: a preprocessor fact, not a windowing header. */
static portico_ui_key_convention native_key_convention(void) {
#if defined(__APPLE__)
    return PORTICO_UI_KEYS_MAC;
#else
    return PORTICO_UI_KEYS_PC;
#endif
}

optics_gfx_result portico_ui_create(const portico_ui_desc *desc, portico_ui **out) {
    if (!out)
        return OPTICS_GFX_ERROR_INVALID_ARGUMENT;
    *out = nullptr;

    const portico_ui_desc d = desc ? *desc : (portico_ui_desc){};
    portico_ui *ui = portico_ui__context_alloc(d.device, sizeof *ui, "context");
    if (!ui)
        return OPTICS_GFX_ERROR_OUT_OF_MEMORY;

    static atomic_uint_fast64_t next_identity = 1;
    ui->identity = atomic_fetch_add_explicit(&next_identity, 1, memory_order_relaxed);
    ui->device = optics_gfx_device_retain(d.device);

    portico_ui_set_theme(ui, d.theme ? *d.theme : portico_ui_theme_default());
    ui->scale = (isfinite(d.scale) && d.scale > 0.0f) ? d.scale : 1.0f;
    ui->text_scale = (d.text_scale > 0.0f && isfinite(d.text_scale)) ? d.text_scale : 1.0f;
    ui->opacity = 1.0f;
    ui->tooltip.opacity = 1.0f;
    ui->clipboard = d.clipboard;
    ui->key_convention =
        (d.key_convention == PORTICO_UI_KEYS_PC || d.key_convention == PORTICO_UI_KEYS_MAC)
            ? d.key_convention
            : native_key_convention();
    ui->dnd_host = d.dnd;

    /* Caret blink clock defaults (ADR-0151). 530 ms is the platform
     * convention every toolkit converged on; the clock starts visible so the
     * first frame after focus shows a caret rather than a gap. The clock is
     * inactive until a *widget* claims the caret (`portico_ui__set_caret_rect`): a
     * host-owned caret has its own clock in the app, and driving it from here
     * as well would make ui report flips the app's painter never made. */
    ui->caret_blink_enabled = true;
    ui->caret_ui_owned = false;
    ui->caret_blink_period_s = (isfinite(d.caret_blink_period_s) && d.caret_blink_period_s > 0.0f)
                                   ? d.caret_blink_period_s
                                   : PORTICO_UI_CARET_BLINK_PERIOD_S;
    ui->caret_phase_s = 0.0f;
    ui->caret_visible = true;
    ui->caret_presented_visible = true;

    size_t arena_bytes = d.arena_bytes ? d.arena_bytes : PORTICO_UI_DEFAULT_ARENA_BYTES;
    optics_gfx_result r = portico_ui__arena_init(ui, &ui->arena, arena_bytes);
    if (r != OPTICS_GFX_OK)
        goto fail_arena;

    uint32_t cap = d.store_capacity ? d.store_capacity : PORTICO_UI_DEFAULT_STORE_CAP;
    r = portico_ui__store_init(ui, cap);
    if (r != OPTICS_GFX_OK)
        goto fail_store;

    /* Shared text engine (text). Always usable: it degrades to
     * monospace metrics internally when no shaping backend or font is
     * available, so widgets never branch on backend presence. Only fails
     * on allocation, which is non-fatal here (text simply stays blank). */
    if (optics_text_create(&(optics_text_desc){.device = ui->device, .scale = ui->scale},
                           &ui->text) != OPTICS_GFX_OK)
        ui->text = nullptr;

    /* Per-context vector icon registry and coverage-mask cache (ADR-0112). */
    portico_ui__icon_registry_init(ui);
    portico_ui__icon_mask_pool_init(ui);

    *out = ui;
    return OPTICS_GFX_OK;

fail_store:
    optics_gfx_arena_deinit(&ui->arena);
fail_arena:
    portico_ui__context_free(d.device, ui, "context");
    optics_gfx_device_release(d.device);
    return r;
}

void portico_ui_release(portico_ui *ui) {
    if (!ui)
        return;
    portico_ui_snapshot_release(ui->presented_snapshot);
    portico_ui__frame_refs_release(ui); /* before the device the images belong to */
    /* Nodes die first. Their state was created during frames, after every
     * subsystem below, so its destructors (ADR-0198) run while text, icons,
     * ghosts and the device are all still alive: reverse order of creation. */
    portico_ui__store_destroy(ui);
    portico_ui__icon_mask_pool_destroy(ui);
    portico_ui__icon_registry_destroy(ui);
    portico_ui__ghost_destroy(ui);
    optics_text_release(ui->text); /* null-safe */
    optics_gfx_arena_deinit(&ui->arena);
    optics_gfx_device *device = ui->device;
    portico_ui__context_free(device, ui, "context");
    if (device) {
        optics_gfx_observe_report_emit(device, OPTICS_GFX_SCOPE_CONTEXT);
        optics_gfx_device_release(device);
    }
}

void portico_ui_set_text_family(portico_ui *ui, portico_ui_text_family family) {
    if (!ui)
        return;
    ui->text_family = (int)family;
}

portico_ui_text_family portico_ui_get_text_family(const portico_ui *ui) {
    return ui ? (portico_ui_text_family)ui->text_family : PORTICO_UI_TEXT_FAMILY_DEFAULT;
}

portico_ui_key_convention portico_ui_get_key_convention(const portico_ui *ui) {
    return ui ? ui->key_convention : native_key_convention();
}

void portico_ui_set_scale(portico_ui *ui, float scale) {
    if (ui && isfinite(scale) && scale > 0.0f) {
        ui->scale = scale;
        optics_text_set_scale(ui->text, scale); /* null-safe */
    }
}

/* Accessibility text scale — see ui.h for the contract. Applied at the
 * resolved-style funnel (style.c) and the explicit-size entry points, so
 * measure/paint/caret stay in agreement with no further invalidation
 * plumbing: font sizes already ride the draw-command hash (drawlist.c),
 * so a factor change re-keys records automatically. */
void portico_ui_set_text_scale(portico_ui *ui, float factor) {
    if (ui && factor > 0.0f && isfinite(factor))
        ui->text_scale = factor;
}

float portico_ui_text_scale(const portico_ui *ui) {
    return ui ? ui->text_scale : 1.0f;
}

void portico_ui_set_language(portico_ui *ui, const char *bcp47) {
    if (ui)
        optics_text_set_language(ui->text, bcp47); /* null-safe */
}

const char *portico_ui_language(const portico_ui *ui) {
    return ui ? optics_text_language(ui->text) : nullptr;
}

float portico_ui_scale(const portico_ui *ui) {
    return ui ? ui->scale : 1.0f;
}

void portico_ui_set_reduced_motion(portico_ui *ui, bool reduced) {
    if (ui)
        ui->reduced_motion = reduced;
}
bool portico_ui_reduced_motion(const portico_ui *ui) {
    return ui && ui->reduced_motion;
}

portico_ui_node_motion portico_ui_node_motion_get(portico_ui *ui, const char *key) {
    if (!ui || !key || !key[0])
        return (portico_ui_node_motion){0.0f, 0.0f};
    portico_ui_id id = portico_ui_current_id(ui, key);
    portico_ui_node *n = portico_ui__store_find(ui, id);
    /* Queries run before opening the widget. A leaving incarnation still
     * occupies its store slot, but its motion belongs to the retired node. */
    if (!n || n->phase == PORTICO_UI_NODE_LEAVING)
        return (portico_ui_node_motion){0.0f, 0.0f};
    n->motion_observed = true;
    return (portico_ui_node_motion){.hover_t = n->hover_t, .active_t = n->active_t};
}

float portico_ui_approach(portico_ui *ui, const char *key, float target, float rate) {
    if (!ui || !key || !key[0])
        return target;
    portico_ui_id id = portico_ui_current_id(ui, key);
    portico_ui_node *n = portico_ui__store_touch(ui, id);
    if (!n)
        return target;
    if (!n->has_anim_value || ui->reduced_motion || rate <= 0.0f) {
        n->anim_value = target;
        n->has_anim_value = true;
        return target;
    }
    n->anim_value = portico_ui__approach(ui, n->anim_value, target, ui->input.dt_seconds, rate);
    return n->anim_value;
}

void portico_ui_set_focus(portico_ui *ui, portico_ui_id id) {
    if (ui) {
        ui->focused_id = id;
        /* Programmatic focus is not keyboard navigation: no focus ring
         * until the next Tab traversal (ADR-0058). */
        ui->focus_visible = false;
    }
}

void portico_ui_a11y_activate(portico_ui *ui, portico_ui_id id) {
    /* Record only; the next build's portico_ui__interact consumes it (ADR-0062).
     * A second call before the frame replaces the first — AT-SPI actions
     * are synchronous/sequential, so one pending slot is enough. */
    portico_ui_node *n = ui ? portico_ui__store_find(ui, id) : nullptr;
    if (n && n->has_prev && n->phase != PORTICO_UI_NODE_LEAVING)
        ui->a11y_activate_id = id;
}
portico_ui_id portico_ui_active(const portico_ui *ui) {
    return ui ? ui->active_id : 0;
}
bool portico_ui_focused(const portico_ui *ui, portico_ui_id id) {
    return ui && ui->focused_id == id;
}
portico_ui_role portico_ui_focused_role(const portico_ui *ui) {
    if (!ui || ui->focused_id == 0)
        return PORTICO_UI_ROLE_NONE;
    const portico_ui_node *n = portico_ui__store_find(ui, ui->focused_id);
    if (!n || n->phase == PORTICO_UI_NODE_LEAVING)
        return PORTICO_UI_ROLE_NONE;
    return n->semantics.role != PORTICO_UI_ROLE_NONE ? n->semantics.role : n->last_role;
}
portico_ui_response portico_ui_get_response(const portico_ui *ui) {
    return ui ? ui->last_response : (portico_ui_response){};
}
portico_ui_cursor_hint portico_ui_get_cursor_hint(const portico_ui *ui) {
    return ui ? ui->cursor_hint : PORTICO_UI_CURSOR_DEFAULT;
}
void portico_ui_set_control_cursor_policy(portico_ui *ui, portico_ui_cursor_policy policy) {
    if (ui)
        ui->control_cursor_policy = policy;
}
void portico_ui_set_cursor_hint(portico_ui *ui, portico_ui_cursor_hint hint) {
    if (ui) {
        ui->cursor_hint = hint;
        ui->cursor_hint_override = hint;
        ui->has_cursor_hint_override = true;
    }
}

portico_ui_node *portico_ui_root(portico_ui *ui) {
    return ui ? ui->root : nullptr;
}
portico_ui_node *portico_ui_find(portico_ui *ui, portico_ui_id id) {
    return ui ? portico_ui__store_find(ui, id) : nullptr;
}

uint64_t portico_ui_generation(const portico_ui *ui) {
    return ui ? ui->generation : 0;
}

uint64_t portico_ui_last_presented_generation(const portico_ui *ui) {
    return ui ? ui->last_presented_generation : 0;
}

/* ---- introspection (ADR-0189) ------------------------------------- */

bool portico_ui_get_stats(const portico_ui *ui, portico_ui_stats *out) {
    if (!ui || !out)
        return false;
    optics_text_stats tstats = {};
    if (ui->text)
        optics_text_get_stats(ui->text, &tstats);
    *out = (portico_ui_stats){
        .live_nodes = ui->store.count,
        .node_capacity = ui->store.cap,
        .damage_rects = ui->last_damage_rects,
        .arena_used = ui->arena.used,
        .arena_capacity = ui->arena.capacity,
        .style_depth = ui->style_top,
        .open_overlays = ui->open_transient_count,
        .overflow = ui->overflow,
        .duplicate_count = ui->duplicate_count,
        .duplicate_id = ui->duplicate_id,
        .duplicate_parent_id = ui->duplicate_parent_id,
        .generation = ui->generation,
        .presented_generation = ui->last_presented_generation,
        .pending_announcements = ui->announce_count,
        .focused_id = ui->focused_id,
        .active_id = ui->active_id,
        .text_glyphs = tstats.glyph_count,
        .text_atlas_pages = tstats.atlas_pages,
        .text_atlas_uploads = tstats.atlas_uploads,
        .pending_feedback = ui->feedback_count,
    };
    /* Between end and the next begin the live answer is exact (a theme change
     * after end can still widen it); during a build the cached count from the
     * last end is the only defined one. */
    if (!ui->building)
        out->damage_rects = portico_ui_damage_rects(ui, nullptr);
    return true;
}

uint32_t portico_ui_node_child_count(const portico_ui_node *n) {
    return n ? n->child_count : 0;
}

portico_ui_band portico_ui_node_band(const portico_ui_node *n) {
    return n ? n->band : PORTICO_UI_BAND_BASE;
}

bool portico_ui_node_style(const portico_ui_node *n, portico_ui_node_style_info *out) {
    if (!n || !out || !n->ui || !n->ui->inspect_captured)
        return false;
    if (n->ui->inspect_capture.id != n->id)
        return false;
    *out = n->ui->inspect_capture;
    return true;
}

bool portico_ui_node_semantics(const portico_ui_node *n, portico_ui_semantics *out) {
    if (!n || n->semantics.role == PORTICO_UI_ROLE_NONE)
        return false;
    if (out)
        *out = n->semantics;
    return true;
}
