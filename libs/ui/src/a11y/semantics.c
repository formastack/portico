/* semantics.c — per-node accessibility record + tree export (ADR-0035).
 *
 * Widgets call portico_ui__node_semantics during the build phase; the host
 * (an AT-SPI bridge, or a test) reads the result through
 * portico_ui_accessibility_walk after portico_ui_end. ui itself links no
 * assistive-technology library — same host separation as input
 * (ADR-0029) and the text backend (ADR-0033). */

#include "../internal.h"
#include "../store/node.h"

void portico_ui__node_semantics(portico_ui *ui, portico_ui_node *n, portico_ui_role role,
                                const char *name, const char *value, uint32_t flags) {
    if (!n)
        return;
    n->semantics.role = role;
    n->last_role = role;
    n->semantics.name = name ? portico_ui__arena_strndup(ui, name, strlen(name)) : nullptr;
    n->semantics.value = value ? portico_ui__arena_strndup(ui, value, strlen(value)) : nullptr;
    n->semantics.flags = flags;
}

void portico_ui__node_retag(portico_ui *ui, portico_ui_node *n, portico_ui_role role,
                            const char *name, uint32_t extra_flags) {
    if (!n)
        return;
    portico_ui__node_semantics(ui, n, role, name, n->semantics.value,
                               n->semantics.flags | extra_flags);
}

void portico_ui__node_describe(portico_ui *ui, portico_ui_node *n, const char *description) {
    if (!n)
        return;
    n->semantics.description =
        description ? portico_ui__arena_strndup(ui, description, strlen(description)) : nullptr;
}

void portico_ui_a11y(portico_ui *ui, const portico_ui_a11y_desc *desc) {
    if (!ui || !desc || !ui->last_node)
        return;
    portico_ui_node *n = ui->last_node;
    if (desc->role) {
        n->semantics.role = desc->role;
        n->last_role = desc->role;
    }
    if (desc->name)
        n->semantics.name = portico_ui__arena_strndup(ui, desc->name, strlen(desc->name));
    if (desc->value)
        n->semantics.value = portico_ui__arena_strndup(ui, desc->value, strlen(desc->value));
    if (desc->description)
        portico_ui__node_describe(ui, n, desc->description);
    n->semantics.flags |= desc->flags;
}

void portico_ui_accessibility_walk(const portico_ui *ui, portico_ui_a11y_visit_fn visit,
                                   void *user) {
    if (ui)
        portico_ui_snapshot_accessibility_walk(ui->presented_snapshot, visit, user);
}
