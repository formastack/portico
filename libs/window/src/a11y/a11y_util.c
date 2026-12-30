/* a11y_util.c — pure helpers for the AT-SPI bridge. See a11y_util.h. */

#include "a11y/a11y_util.h"

#include "input/platform_text.h"

#include <stdlib.h>
#include <string.h>

/* The single source of truth for what a role can be acted on with. The three
 * transports derive their interface/pattern/attribute sets from this, so a role
 * cannot gain a behaviour in one and not the others. The switch is exhaustive on
 * purpose: a new role fails to compile until it is classified. */
uint32_t portico_window_a11y__affordances(portico_window_role r) {
    switch (r) {
    case PORTICO_WINDOW_ROLE_BUTTON:
    case PORTICO_WINDOW_ROLE_LINK:
    case PORTICO_WINDOW_ROLE_COLUMN_HEADER:
        return PORTICO_WINDOW_A11Y__INVOKE;
    case PORTICO_WINDOW_ROLE_MENU:
    case PORTICO_WINDOW_ROLE_TREE:
    case PORTICO_WINDOW_ROLE_TABLE:
        return 0; /* containers: reached through their children */
    case PORTICO_WINDOW_ROLE_MENUITEM:
        return PORTICO_WINDOW_A11Y__INVOKE | PORTICO_WINDOW_A11Y__SELECT_ITEM;
    case PORTICO_WINDOW_ROLE_TREEITEM:
        return PORTICO_WINDOW_A11Y__INVOKE | PORTICO_WINDOW_A11Y__SELECT_ITEM |
               PORTICO_WINDOW_A11Y__EXPAND_COLLAPSE;
    case PORTICO_WINDOW_ROLE_ROW:
        return PORTICO_WINDOW_A11Y__SELECT_ITEM;
    case PORTICO_WINDOW_ROLE_CHECKBOX:
    case PORTICO_WINDOW_ROLE_RADIO:
        return PORTICO_WINDOW_A11Y__TOGGLE | PORTICO_WINDOW_A11Y__INVOKE;
    case PORTICO_WINDOW_ROLE_DISCLOSURE:
        return PORTICO_WINDOW_A11Y__EXPAND_COLLAPSE | PORTICO_WINDOW_A11Y__INVOKE;
    case PORTICO_WINDOW_ROLE_SLIDER:
        return PORTICO_WINDOW_A11Y__VALUE;
    case PORTICO_WINDOW_ROLE_PROGRESS:
        return PORTICO_WINDOW_A11Y__VALUE;
    case PORTICO_WINDOW_ROLE_TEXTFIELD:
    case PORTICO_WINDOW_ROLE_TEXTAREA:
        return PORTICO_WINDOW_A11Y__TEXT;
    case PORTICO_WINDOW_ROLE_NONE:
    case PORTICO_WINDOW_ROLE_GROUP:
    case PORTICO_WINDOW_ROLE_LABEL:
    case PORTICO_WINDOW_ROLE_SCROLLAREA:
    case PORTICO_WINDOW_ROLE_DIALOG:
        return 0;
    }
    return 0;
}

/* AT-SPI exposes one activation verb ("click", ADR-0062) for every role its
 * Action interface is advertised on. */
bool portico_window_a11y__supports_action(portico_window_role r) {
    return (portico_window_a11y__affordances(r) &
            (PORTICO_WINDOW_A11Y__INVOKE | PORTICO_WINDOW_A11Y__TOGGLE |
             PORTICO_WINDOW_A11Y__EXPAND_COLLAPSE)) != 0;
}

bool portico_window_a11y__supports_text(portico_window_role r) {
    return (portico_window_a11y__affordances(r) & PORTICO_WINDOW_A11Y__TEXT) != 0;
}

bool portico_window_a11y__supports_value(portico_window_role r) {
    return (portico_window_a11y__affordances(r) & PORTICO_WINDOW_A11Y__VALUE) != 0;
}

portico_window_uia_control_type portico_window_a11y__uia_control_type(portico_window_role r) {
    switch (r) {
    case PORTICO_WINDOW_ROLE_BUTTON:
    case PORTICO_WINDOW_ROLE_DISCLOSURE:
        return PORTICO_WINDOW_UIA_BUTTON;
    case PORTICO_WINDOW_ROLE_CHECKBOX:
        return PORTICO_WINDOW_UIA_CHECKBOX;
    case PORTICO_WINDOW_ROLE_SLIDER:
        return PORTICO_WINDOW_UIA_SLIDER;
    case PORTICO_WINDOW_ROLE_SCROLLAREA:
        return PORTICO_WINDOW_UIA_PANE;
    case PORTICO_WINDOW_ROLE_TEXTFIELD:
    case PORTICO_WINDOW_ROLE_TEXTAREA:
        return PORTICO_WINDOW_UIA_EDIT;
    case PORTICO_WINDOW_ROLE_MENU:
        return PORTICO_WINDOW_UIA_MENU;
    case PORTICO_WINDOW_ROLE_RADIO:
        return PORTICO_WINDOW_UIA_RADIOBUTTON;
    case PORTICO_WINDOW_ROLE_DIALOG:
        return PORTICO_WINDOW_UIA_WINDOW;
    case PORTICO_WINDOW_ROLE_PROGRESS:
        return PORTICO_WINDOW_UIA_PROGRESSBAR;
    case PORTICO_WINDOW_ROLE_TABLE:
        return PORTICO_WINDOW_UIA_DATAGRID;
    case PORTICO_WINDOW_ROLE_ROW:
        return PORTICO_WINDOW_UIA_DATAITEM;
    case PORTICO_WINDOW_ROLE_MENUITEM:
        return PORTICO_WINDOW_UIA_MENUITEM;
    case PORTICO_WINDOW_ROLE_LINK:
        return PORTICO_WINDOW_UIA_HYPERLINK;
    case PORTICO_WINDOW_ROLE_COLUMN_HEADER:
        return PORTICO_WINDOW_UIA_HEADERITEM;
    case PORTICO_WINDOW_ROLE_TREE:
        return PORTICO_WINDOW_UIA_TREE;
    case PORTICO_WINDOW_ROLE_TREEITEM:
        return PORTICO_WINDOW_UIA_TREEITEM;
    case PORTICO_WINDOW_ROLE_GROUP:
        return PORTICO_WINDOW_UIA_GROUP;
    case PORTICO_WINDOW_ROLE_LABEL:
        return PORTICO_WINDOW_UIA_TEXT;
    case PORTICO_WINDOW_ROLE_NONE:
        return PORTICO_WINDOW_UIA_CUSTOM;
    }
    return PORTICO_WINDOW_UIA_CUSTOM;
}

const char *portico_window_a11y__cocoa_role(portico_window_role r) {
    switch (r) {
    case PORTICO_WINDOW_ROLE_BUTTON:
    case PORTICO_WINDOW_ROLE_DISCLOSURE:
    case PORTICO_WINDOW_ROLE_COLUMN_HEADER:
        return "AXButton";
    case PORTICO_WINDOW_ROLE_CHECKBOX:
        return "AXCheckBox";
    case PORTICO_WINDOW_ROLE_SLIDER:
        return "AXSlider";
    case PORTICO_WINDOW_ROLE_SCROLLAREA:
        return "AXScrollArea";
    case PORTICO_WINDOW_ROLE_TEXTFIELD:
        return "AXTextField";
    case PORTICO_WINDOW_ROLE_TEXTAREA:
        return "AXTextArea";
    case PORTICO_WINDOW_ROLE_MENU:
        return "AXMenu";
    case PORTICO_WINDOW_ROLE_RADIO:
        return "AXRadioButton";
    case PORTICO_WINDOW_ROLE_DIALOG:
        return "AXWindow";
    case PORTICO_WINDOW_ROLE_PROGRESS:
        return "AXProgressIndicator";
    case PORTICO_WINDOW_ROLE_TABLE:
        return "AXTable";
    case PORTICO_WINDOW_ROLE_ROW:
        return "AXRow";
    case PORTICO_WINDOW_ROLE_MENUITEM:
        return "AXMenuItem";
    case PORTICO_WINDOW_ROLE_LINK:
        return "AXLink";
    case PORTICO_WINDOW_ROLE_TREE:
        return "AXOutline";
    case PORTICO_WINDOW_ROLE_TREEITEM:
        return "AXRow";
    case PORTICO_WINDOW_ROLE_LABEL:
        return "AXStaticText";
    case PORTICO_WINDOW_ROLE_GROUP:
    case PORTICO_WINDOW_ROLE_NONE:
        return "AXGroup";
    }
    return "AXGroup";
}

/* The single advertised action is "click" (ADR-0062): one activation verb
 * every actionable role shares; AT clients invoke it via DoAction(0). */
const char *portico_window_a11y__action_name(portico_window_role r) {
    return portico_window_a11y__supports_action(r) ? "click" : nullptr;
}

double portico_window_a11y__parse_value(const char *s) {
    if (!s || !*s)
        return 0.0;
    /* strtod skips leading whitespace and parses as much as is valid; a
     * non-numeric readout (e.g. a label accidentally queried) yields 0.0
     * because end == s after the parse. */
    char *end = nullptr;
    double v = strtod(s, &end);
    if (end == s)
        return 0.0;
    return v;
}

int portico_window_a11y__char_count_utf8(const char *s) {
    if (!s)
        return 0;
    /* AT-SPI Text offsets count Unicode code points, not bytes or UTF-16
     * units. A UTF-8 leading byte is any byte not in the 10xxxxxx
     * continuation range, so counting those gives the code-point count. */
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if ((*p & 0xC0) != 0x80)
            n++;
    return n;
}

/* ------------------------------------------------------------------ */
/*  Role / state mapping                                               */
/* ------------------------------------------------------------------ */

portico_window_atspi_role portico_window_a11y__map_role(portico_window_role r) {
    switch (r) {
    case PORTICO_WINDOW_ROLE_LABEL:
        return PORTICO_WINDOW_ATSPI_ROLE_LABEL;
    case PORTICO_WINDOW_ROLE_BUTTON:
        return PORTICO_WINDOW_ATSPI_ROLE_PUSH_BUTTON;
    case PORTICO_WINDOW_ROLE_CHECKBOX:
        return PORTICO_WINDOW_ATSPI_ROLE_CHECK_BOX;
    case PORTICO_WINDOW_ROLE_SLIDER:
        return PORTICO_WINDOW_ATSPI_ROLE_SLIDER;
    case PORTICO_WINDOW_ROLE_DISCLOSURE:
        return PORTICO_WINDOW_ATSPI_ROLE_TOGGLE_BUTTON;
    case PORTICO_WINDOW_ROLE_SCROLLAREA:
        return PORTICO_WINDOW_ATSPI_ROLE_SCROLL_PANE;
    case PORTICO_WINDOW_ROLE_TEXTFIELD:
        return PORTICO_WINDOW_ATSPI_ROLE_ENTRY;
    case PORTICO_WINDOW_ROLE_TEXTAREA:
        return PORTICO_WINDOW_ATSPI_ROLE_TEXT;
    case PORTICO_WINDOW_ROLE_MENU:
        return PORTICO_WINDOW_ATSPI_ROLE_MENU;
    case PORTICO_WINDOW_ROLE_RADIO:
        return PORTICO_WINDOW_ATSPI_ROLE_RADIO_BUTTON;
    case PORTICO_WINDOW_ROLE_GROUP:
        return PORTICO_WINDOW_ATSPI_ROLE_PANEL;
    case PORTICO_WINDOW_ROLE_DIALOG:
        return PORTICO_WINDOW_ATSPI_ROLE_DIALOG;
    case PORTICO_WINDOW_ROLE_PROGRESS:
        return PORTICO_WINDOW_ATSPI_ROLE_PROGRESS_BAR;
    case PORTICO_WINDOW_ROLE_TABLE:
        return PORTICO_WINDOW_ATSPI_ROLE_TABLE;
    case PORTICO_WINDOW_ROLE_ROW:
        return PORTICO_WINDOW_ATSPI_ROLE_TABLE_ROW;
    case PORTICO_WINDOW_ROLE_MENUITEM:
        return PORTICO_WINDOW_ATSPI_ROLE_MENU_ITEM;
    case PORTICO_WINDOW_ROLE_LINK:
        return PORTICO_WINDOW_ATSPI_ROLE_LINK;
    case PORTICO_WINDOW_ROLE_COLUMN_HEADER:
        return PORTICO_WINDOW_ATSPI_ROLE_COLUMN_HEADER;
    case PORTICO_WINDOW_ROLE_TREE:
        return PORTICO_WINDOW_ATSPI_ROLE_TREE;
    case PORTICO_WINDOW_ROLE_TREEITEM:
        return PORTICO_WINDOW_ATSPI_ROLE_TREE_ITEM;
    case PORTICO_WINDOW_ROLE_NONE:
    default:
        return PORTICO_WINDOW_ATSPI_ROLE_UNKNOWN;
    }
}

const char *portico_window_a11y__role_name(portico_window_atspi_role r) {
    switch (r) {
    case PORTICO_WINDOW_ATSPI_ROLE_PUSH_BUTTON:
        return "push button";
    case PORTICO_WINDOW_ATSPI_ROLE_CHECK_BOX:
        return "check box";
    case PORTICO_WINDOW_ATSPI_ROLE_RADIO_BUTTON:
        return "radio button";
    case PORTICO_WINDOW_ATSPI_ROLE_SLIDER:
        return "slider";
    case PORTICO_WINDOW_ATSPI_ROLE_LABEL:
        return "label";
    case PORTICO_WINDOW_ATSPI_ROLE_PANEL:
        return "panel";
    case PORTICO_WINDOW_ATSPI_ROLE_SCROLL_PANE:
        return "scroll pane";
    case PORTICO_WINDOW_ATSPI_ROLE_ENTRY:
        return "entry";
    case PORTICO_WINDOW_ATSPI_ROLE_TEXT:
        return "text";
    case PORTICO_WINDOW_ATSPI_ROLE_TOGGLE_BUTTON:
        return "toggle button";
    case PORTICO_WINDOW_ATSPI_ROLE_MENU:
        return "menu";
    case PORTICO_WINDOW_ATSPI_ROLE_MENU_ITEM:
        return "menu item";
    case PORTICO_WINDOW_ATSPI_ROLE_LINK:
        return "link";
    case PORTICO_WINDOW_ATSPI_ROLE_DIALOG:
        return "dialog";
    case PORTICO_WINDOW_ATSPI_ROLE_PROGRESS_BAR:
        return "progress bar";
    case PORTICO_WINDOW_ATSPI_ROLE_TABLE:
        return "table";
    case PORTICO_WINDOW_ATSPI_ROLE_TABLE_ROW:
        return "table row";
    case PORTICO_WINDOW_ATSPI_ROLE_COLUMN_HEADER:
        return "column header";
    case PORTICO_WINDOW_ATSPI_ROLE_TREE:
        return "tree";
    case PORTICO_WINDOW_ATSPI_ROLE_TREE_ITEM:
        return "tree item";
    case PORTICO_WINDOW_ATSPI_ROLE_FRAME:
        return "frame";
    default:
        return "unknown";
    }
}

/* Pack a state bit into the (lo, hi) pair. */
static void state_set(uint32_t *lo, uint32_t *hi, int bit) {
    if (bit < 32)
        *lo |= (1u << bit);
    else
        *hi |= (1u << (bit - 32));
}

void portico_window_a11y__state_bits(uint32_t flags, uint32_t *out_lo, uint32_t *out_hi) {
    uint32_t lo = 0, hi = 0;
    /* Every widget is focusable+enabled+sensitive+showing unless the ui
     * DISABLED flag is set. */
    if (!(flags & PORTICO_WINDOW_A11Y_DISABLED)) {
        state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_FOCUSABLE);
        state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_ENABLED);
        state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_SENSITIVE);
    }
    state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_SHOWING);
    if (flags & PORTICO_WINDOW_A11Y_FOCUSED)
        state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_FOCUSED);
    if (flags & PORTICO_WINDOW_A11Y_CHECKED)
        state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_CHECKED);
    if (flags & PORTICO_WINDOW_A11Y_EXPANDED)
        state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_EXPANDED);
    if (flags & PORTICO_WINDOW_A11Y_SELECTED)
        state_set(&lo, &hi, PORTICO_WINDOW_ATSPI_STATE_SELECTED);
    *out_lo = lo;
    *out_hi = hi;
}

/* ------------------------------------------------------------------ */
/*  Per-frame tree diff                                                */
/* ------------------------------------------------------------------ */

void portico_window_a11y__node_fill(portico_window_a11y__node *dst,
                                    const portico_window_semantics *s, portico_window_node_id id,
                                    portico_window_node_id parent,
                                    const portico_window_a11y__node *cur, size_t n_cur) {
    dst->id = id;
    dst->parent = parent;
    dst->role = s->role;
    portico_window_utf8_copy(dst->name, sizeof dst->name, s->name);
    portico_window_utf8_copy(dst->value, sizeof dst->value, s->value);
    portico_window_utf8_copy(dst->description, sizeof dst->description, s->description);
    dst->flags = s->flags;
    /* Sibling index: count of already-walked nodes with the same parent.
     * The walk is pre-order, so the index is stable for the whole frame. */
    int32_t index = 0;
    for (size_t i = 0; i < n_cur; i++)
        if (cur[i].parent == parent)
            index++;
    dst->index = index;
}

static const portico_window_a11y__node *find_by_id(const portico_window_a11y__node *nodes, size_t n,
                                                   portico_window_node_id id) {
    for (size_t i = 0; i < n; i++)
        if (nodes[i].id == id)
            return &nodes[i];
    return nullptr;
}

/* Code points in a byte span of valid UTF-8 (same lead-byte counting as
 * portico_window_a11y__char_count_utf8, bounded by length instead of NUL). */
static int32_t span_codepoints(const char *s, size_t bytes) {
    int32_t n = 0;
    for (size_t i = 0; i < bytes; i++)
        if (((unsigned char)s[i] & 0xC0) != 0x80)
            n++;
    return n;
}

bool portico_window_a11y__text_delta_of(const char *prev, const char *cur,
                                        portico_window_a11y__text_delta *out) {
    if (!prev)
        prev = "";
    if (!cur)
        cur = "";
    size_t lp = strlen(prev), lc = strlen(cur);

    /* Longest common byte prefix, then back off to a code-point boundary
     * (byte-level equality can stop mid-sequence: "é" vs "è" share C3). */
    size_t p = 0;
    size_t pmax = lp < lc ? lp : lc;
    while (p < pmax && prev[p] == cur[p])
        p++;
    while (p > 0 && ((unsigned char)prev[p] & 0xC0) == 0x80)
        p--;

    /* Longest common byte suffix not overlapping the prefix, likewise
     * backed off to a boundary. The suffix bytes are identical in both
     * strings, so checking `prev` suffices. */
    size_t e = 0;
    size_t emax = (lp < lc ? lp : lc) - p;
    while (e < emax && prev[lp - 1 - e] == cur[lc - 1 - e])
        e++;
    while (e > 0 && ((unsigned char)prev[lp - e] & 0xC0) == 0x80)
        e--;

    size_t rb = lp - p - e; /* removed byte run  */
    size_t ib = lc - p - e; /* inserted byte run */
    if (rb == 0 && ib == 0)
        return false;

    out->offset = span_codepoints(prev, p);
    out->removed_text = prev + p;
    out->removed_bytes = rb;
    out->removed = span_codepoints(prev + p, rb);
    out->inserted_text = cur + p;
    out->inserted_bytes = ib;
    out->inserted = span_codepoints(cur + p, ib);
    return true;
}

size_t portico_window_a11y__diff(const portico_window_a11y__node *prev, size_t n_prev,
                                 const portico_window_a11y__node *cur, size_t n_cur,
                                 portico_window_a11y__event *out, size_t cap) {
    size_t n = 0;
#define PUSH(ev)                                                                                   \
    do {                                                                                           \
        if (n < cap)                                                                               \
            out[n] = (ev);                                                                         \
        n++;                                                                                       \
    } while (0)

    /* Removals first (clients drop the subtree before additions land). */
    for (size_t i = 0; i < n_prev; i++) {
        const portico_window_a11y__node *p = &prev[i];
        if (!find_by_id(cur, n_cur, p->id)) {
            PUSH(((portico_window_a11y__event){.kind = PORTICO_WINDOW_A11Y__EV_REMOVE,
                                               .id = p->id,
                                               .parent = p->parent,
                                               .index = p->index,
                                               .prev_node = p}));
        }
    }

    /* Additions. */
    for (size_t i = 0; i < n_cur; i++) {
        const portico_window_a11y__node *c = &cur[i];
        if (!find_by_id(prev, n_prev, c->id)) {
            PUSH(((portico_window_a11y__event){.kind = PORTICO_WINDOW_A11Y__EV_ADD,
                                               .id = c->id,
                                               .parent = c->parent,
                                               .index = c->index,
                                               .node = c}));
        }
    }

    /* In-place changes for nodes present in both frames. */
    for (size_t i = 0; i < n_cur; i++) {
        const portico_window_a11y__node *c = &cur[i];
        const portico_window_a11y__node *p = find_by_id(prev, n_prev, c->id);
        if (!p)
            continue;
        if (c->role != p->role) {
            PUSH(((portico_window_a11y__event){
                .kind = PORTICO_WINDOW_A11Y__EV_ROLE, .id = c->id, .role = c->role, .node = c}));
        }
        if (strcmp(c->name, p->name) != 0) {
            PUSH(((portico_window_a11y__event){
                .kind = PORTICO_WINDOW_A11Y__EV_NAME, .id = c->id, .node = c}));
        }
        if (portico_window_a11y__supports_value(c->role) && strcmp(c->value, p->value) != 0) {
            PUSH(((portico_window_a11y__event){
                .kind = PORTICO_WINDOW_A11Y__EV_VALUE, .id = c->id, .node = c}));
        }
        /* Text nodes (ADR-0062): emit the edit delta for TextChanged; the
         * common prefix/suffix split gives orca's typing echo exactly what
         * it listens for. */
        if (portico_window_a11y__supports_text(c->role) && strcmp(c->value, p->value) != 0) {
            portico_window_a11y__text_delta d;
            if (portico_window_a11y__text_delta_of(p->value, c->value, &d)) {
                PUSH(((portico_window_a11y__event){
                    .kind = PORTICO_WINDOW_A11Y__EV_TEXT, .id = c->id, .text = d, .node = c}));
            }
        }
        static const struct {
            uint32_t flag;
            int32_t atspi_state;
        } tracked[] = {
            {PORTICO_WINDOW_A11Y_CHECKED, PORTICO_WINDOW_ATSPI_STATE_CHECKED},
            {PORTICO_WINDOW_A11Y_EXPANDED, PORTICO_WINDOW_ATSPI_STATE_EXPANDED},
            {PORTICO_WINDOW_A11Y_SELECTED, PORTICO_WINDOW_ATSPI_STATE_SELECTED},
        };
        for (size_t t = 0; t < sizeof tracked / sizeof tracked[0]; t++) {
            bool was = (p->flags & tracked[t].flag) != 0;
            bool is = (c->flags & tracked[t].flag) != 0;
            if (was != is) {
                PUSH(((portico_window_a11y__event){.kind = is ? PORTICO_WINDOW_A11Y__EV_STATE_ON
                                                              : PORTICO_WINDOW_A11Y__EV_STATE_OFF,
                                                   .id = c->id,
                                                   .state = tracked[t].atspi_state,
                                                   .node = c}));
            }
        }
    }
#undef PUSH
    return n;
}
