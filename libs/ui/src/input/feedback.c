/* feedback.c — semantic interaction feedback channel (ADR-0213).
 *
 * A fixed-capacity ring in the ui context: queueing, role resolution, and
 * draining are strictly allocation-free. The host decides what audio, haptic,
 * or telemetry system consumes the events; Portico never embeds an audio
 * backend or asset decoder (ADR-0174).
 */

#include "../internal.h"
#include "input.h"
#include <portico/ui.h>

static_assert(PORTICO_UI_FEEDBACK_SLOTS <= UINT8_MAX, "ring indices are uint8_t");

static void pop_oldest(portico_ui *ui) {
    ui->feedback_head = (uint8_t)((ui->feedback_head + 1u) % PORTICO_UI_FEEDBACK_SLOTS);
    ui->feedback_count--;
    if (ui->feedback_prior)
        ui->feedback_prior--;
}

void portico_ui__feedback_push(portico_ui *ui, portico_ui_feedback_kind kind, portico_ui_id id,
                               portico_ui_role role, uint32_t tag, float value) {
    if (!ui || ui->feedback_suppressed || kind == PORTICO_UI_FEEDBACK_NONE ||
        kind > PORTICO_UI_FEEDBACK_CUSTOM)
        return;

    /* Full ring: drop the oldest, keep the newest. */
    if (ui->feedback_count >= PORTICO_UI_FEEDBACK_SLOTS)
        pop_oldest(ui);
    const uint8_t slot =
        (uint8_t)((ui->feedback_head + ui->feedback_count) % PORTICO_UI_FEEDBACK_SLOTS);
    ui->feedback_ring[slot] = (portico_ui_feedback_event){
        .kind = kind,
        .id = id,
        .role = role,
        .tag = tag,
        .value = value,
    };
    ui->feedback_count++;
}

void portico_ui__feedback_replace(portico_ui *ui, portico_ui_id id,
                                  portico_ui_feedback_kind from_kind,
                                  portico_ui_feedback_kind to_kind) {
    if (!ui || ui->feedback_suppressed || to_kind == PORTICO_UI_FEEDBACK_NONE ||
        to_kind > PORTICO_UI_FEEDBACK_CUSTOM)
        return;

    /* Walk backwards from the newest entry so a widget that already emitted
     * CLICK in portico_ui__interact upgrades it in place (e.g. TOGGLE_ON /
     * TOGGLE_OFF / SUBMIT) without double-firing. */
    for (uint8_t i = ui->feedback_count; i > ui->feedback_prior; i--) {
        const uint8_t slot = (uint8_t)((ui->feedback_head + i - 1u) % PORTICO_UI_FEEDBACK_SLOTS);
        portico_ui_feedback_event *ev = &ui->feedback_ring[slot];
        if (ev->id == id && ev->kind == from_kind) {
            ev->kind = to_kind;
            return;
        }
    }
    portico_ui__feedback_push(ui, to_kind, id, PORTICO_UI_ROLE_NONE, 0, 0.0f);
}

void portico_ui__feedback_drop(portico_ui *ui, portico_ui_id id, portico_ui_feedback_kind kind) {
    if (!ui || ui->feedback_suppressed || ui->feedback_count == 0 ||
        kind == PORTICO_UI_FEEDBACK_NONE)
        return;

    /* Remove the newest matching (id, kind) entry, preserving FIFO order. */
    for (uint8_t i = ui->feedback_count; i > ui->feedback_prior; i--) {
        const uint8_t idx = (uint8_t)(i - 1u);
        const uint8_t slot = (uint8_t)((ui->feedback_head + idx) % PORTICO_UI_FEEDBACK_SLOTS);
        if (ui->feedback_ring[slot].id == id && ui->feedback_ring[slot].kind == kind) {
            for (uint8_t j = idx; j + 1u < ui->feedback_count; j++) {
                const uint8_t dst = (uint8_t)((ui->feedback_head + j) % PORTICO_UI_FEEDBACK_SLOTS);
                const uint8_t src =
                    (uint8_t)((ui->feedback_head + j + 1u) % PORTICO_UI_FEEDBACK_SLOTS);
                ui->feedback_ring[dst] = ui->feedback_ring[src];
            }
            ui->feedback_count--;
            return;
        }
    }
}

void portico_ui__feedback_resolve_roles(portico_ui *ui) {
    if (!ui)
        return;
    for (uint8_t i = ui->feedback_prior; i < ui->feedback_count; i++) {
        const uint8_t slot = (uint8_t)((ui->feedback_head + i) % PORTICO_UI_FEEDBACK_SLOTS);
        portico_ui_feedback_event *ev = &ui->feedback_ring[slot];
        if (ev->role == PORTICO_UI_ROLE_NONE && ev->id != 0) {
            const portico_ui_node *n = portico_ui__store_find(ui, ev->id);
            if (n)
                ev->role = n->semantics.role;
        }
    }
}

PORTICO_UI_API void portico_ui_emit_feedback(portico_ui *ui, const portico_ui_feedback_opts *opts) {
    if (!ui || !opts)
        return;
    portico_ui__feedback_push(ui, opts->kind, opts->id, opts->role, opts->tag, opts->value);
}

PORTICO_UI_API bool portico_ui_take_feedback(portico_ui *ui, portico_ui_feedback_event *out) {
    if (!ui || !out || ui->feedback_count == 0)
        return false;

    const uint8_t slot = ui->feedback_head;
    *out = ui->feedback_ring[slot];
    pop_oldest(ui);
    return true;
}
