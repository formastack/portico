/* id.c — widget identity: FNV-1a hashing over an id stack (ADR-0026). */

#include "../internal.h"
#include "../store/node.h"

#define PORTICO_UI_FNV_OFFSET 1469598103934665603ull
#define PORTICO_UI_FNV_PRIME 1099511628211ull

uint64_t portico_ui__hash(const void *data, size_t len, uint64_t seed) {
    const unsigned char *p = (const unsigned char *)data;
    uint64_t h = seed ? seed : PORTICO_UI_FNV_OFFSET;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= PORTICO_UI_FNV_PRIME;
    }
    return h;
}

portico_ui_id portico_ui__id_top(const portico_ui *ui) {
    /* Hosts can address root widgets before the first begin. */
    return ui->id_top ? ui->id_stack[ui->id_top - 1] : portico_ui__hash("##root", 6, 0);
}

/* The visible part of a key: everything before a "##" suffix. A key without
 * one is returned as is; otherwise the prefix is arena-copied for the frame. */
const char *portico_ui__key_label(portico_ui *ui, const char *key) {
    if (!key)
        return "";
    const char *hash = strstr(key, "##");
    if (!hash)
        return key;
    return portico_ui__arena_strndup(ui, key, (size_t)(hash - key));
}

/* Keyed id: (scope, key). The full key — including any "##suffix" — seeds
 * the hash, so "OK##save" and "OK##discard" are distinct (ADR-0026). Every
 * widget that derives its id from a caller string funnels through here, so
 * this is also the single borrow-registration point (ADR-0085, debug only).
 * An empty key has no identity of its own; callers resolve it positionally
 * through portico_ui__gen_id instead of hashing it. */
portico_ui_id portico_ui__gen_widget_id(portico_ui *ui, const char *key) {
    portico_ui__borrow_register(ui, key);
    portico_ui_id id = portico_ui__hash(key, strlen(key), portico_ui__id_top(ui));
    return id ? id : 1; /* 0 is reserved "no id" */
}

/* Positional id: (scope, kind, sibling sequence). A per-parent sequence
 * counter disambiguates siblings and gives each loop iteration's node a
 * distinct scope automatically. */
portico_ui_id portico_ui__gen_container_id(portico_ui *ui, const char *kind) {
    uint64_t scope = portico_ui__id_top(ui);
    portico_ui_node *parent = portico_ui__open_container(ui);
    uint32_t seq = parent ? parent->child_seq++ : 0;
    portico_ui_id id = portico_ui__hash(kind, strlen(kind), scope);
    id = portico_ui__hash(&seq, sizeof seq, id);
    return id ? id : 1;
}

static bool nonempty(const char *s) {
    return s && s[0];
}

/* The identity rule (ADR-0203, amending ADR-0026). In order:
 *   1. an explicit box.id                    -> keyed by it;
 *   2. the label that *names* an interactive widget (button, checkbox,
 *      slider, selectable) -> keyed by it, so focus / press / animation
 *      state follows the control when siblings move;
 *   3. anything else                         -> positional by `kind`.
 * Content (text, separators, icons, images) never passes a `name`: its
 * text is data, and two equal paragraphs are two nodes, not a collision. */
portico_ui_id portico_ui__gen_id(portico_ui *ui, const char *explicit_id, const char *name,
                                 const char *kind) {
    if (nonempty(explicit_id))
        return portico_ui__gen_widget_id(ui, explicit_id);
    if (nonempty(name))
        return portico_ui__gen_widget_id(ui, name);
    return portico_ui__gen_container_id(ui, kind);
}

/* ---- public id stack ---- */

void portico_ui_push_id(portico_ui *ui, const char *seed) {
    if (ui->id_top >= PORTICO_UI_ID_STACK_MAX) {
        portico_ui__flag_overflow(ui, PORTICO_UI_OVERFLOW_ID_STACK);
        return;
    }
    const char *s = seed ? seed : "";
    portico_ui_id id = portico_ui__hash(s, strlen(s), portico_ui__id_top(ui));
    ui->id_stack[ui->id_top++] = id ? id : 1;
}

void portico_ui_push_id_int(portico_ui *ui, int64_t seed) {
    if (ui->id_top >= PORTICO_UI_ID_STACK_MAX) {
        portico_ui__flag_overflow(ui, PORTICO_UI_OVERFLOW_ID_STACK);
        return;
    }
    portico_ui_id id = portico_ui__hash(&seed, sizeof seed, portico_ui__id_top(ui));
    ui->id_stack[ui->id_top++] = id ? id : 1;
}

void portico_ui_pop_id(portico_ui *ui) {
    if (ui->id_top)
        ui->id_top--;
}

portico_ui_id portico_ui_current_id(const portico_ui *ui, const char *key) {
    /* Mirrors rule 1/2 of portico_ui__gen_id: only keyed ids are computable
     * ahead of time. An empty key names nothing (positional ids depend on
     * sibling order), so it reports "no id". */
    if (!nonempty(key))
        return 0;
    portico_ui_id id = portico_ui__hash(key, strlen(key), portico_ui__id_top(ui));
    return id ? id : 1;
}
