/* test_id.c — identity stability and scoping (ADR-0003). CPU-only. */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(ui != nullptr);

    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    /* identity is stable across frames for the same label + scope */
    portico_ui_begin(ui, &in);
    portico_ui_id a1 = portico_ui_current_id(ui, "X");
    portico_ui_test_end(ui);

    portico_ui_begin(ui, &in);
    portico_ui_id a2 = portico_ui_current_id(ui, "X");
    portico_ui_test_end(ui);
    OT_EXPECT(a1 == a2);
    OT_EXPECT(a1 != 0);

    /* a pushed scope changes the id */
    portico_ui_begin(ui, &in);
    portico_ui_id base = portico_ui_current_id(ui, "X");
    portico_ui_push_id(ui, "panel");
    portico_ui_id scoped = portico_ui_current_id(ui, "X");
    portico_ui_pop_id(ui);
    portico_ui_id back = portico_ui_current_id(ui, "X");
    portico_ui_test_end(ui);
    OT_EXPECT(base != scoped);
    OT_EXPECT(base == back);

    /* loop indices disambiguate identical labels */
    portico_ui_begin(ui, &in);
    portico_ui_push_id_int(ui, 0);
    portico_ui_id row0 = portico_ui_current_id(ui, "row");
    portico_ui_pop_id(ui);
    portico_ui_push_id_int(ui, 1);
    portico_ui_id row1 = portico_ui_current_id(ui, "row");
    portico_ui_pop_id(ui);
    portico_ui_test_end(ui);
    OT_EXPECT(row0 != row1);

    /* Identity rule (ADR-0203). Content is positional: equal text, label-less
     * separators and icons are distinct nodes, never a collision. */
    portico_ui_begin(ui, &in);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "duplicate"});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "duplicate"});
    portico_ui_separator(ui, nullptr);
    portico_ui_separator(ui, nullptr);
    portico_ui_icon(ui, &(portico_ui_icon_opts){.id = PORTICO_UI_ICON_CHECK, .size = 12.0f});
    portico_ui_icon(ui, &(portico_ui_icon_opts){.id = PORTICO_UI_ICON_CHECK, .size = 12.0f});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_test_duplicates(ui) == 0);
    OT_EXPECT(portico_ui_node_child_count(portico_ui_root(ui)) == 6);

    /* Label-less interactive widgets (icon-only buttons, id-less fields) are
     * positional too: siblings never collide. */
    static char buf_a[8], buf_b[8];
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.icon = PORTICO_UI_ICON_CHEVRON_LEFT});
    portico_ui_button(ui, &(portico_ui_button_opts){.icon = PORTICO_UI_ICON_CHEVRON_RIGHT});
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){.buf = buf_a, .cap = sizeof buf_a});
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){.buf = buf_b, .cap = sizeof buf_b});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_test_duplicates(ui) == 0);
    OT_EXPECT(portico_ui_node_child_count(portico_ui_root(ui)) == 4);
    /* An empty key names nothing: it cannot be computed ahead of time. */
    OT_EXPECT(portico_ui_current_id(ui, "") == 0);

    /* A label that *names* an interactive widget is its key: state follows
     * the control when siblings move, and two equal names collide. The
     * diagnostic identifies the first collision and its parent. */
    portico_ui_begin(ui, &in);
    portico_ui_id save_id = portico_ui_current_id(ui, "Save");
    portico_ui_id root_id = portico_ui_node_id(portico_ui_root(ui));
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "Save"});
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "Save"});
    portico_ui_test_end(ui);
    portico_ui_stats stats = {};
    OT_EXPECT(portico_ui_get_stats(ui, &stats));
    OT_EXPECT(stats.duplicate_count == 1);
    OT_EXPECT(stats.duplicate_id == save_id);
    OT_EXPECT(stats.duplicate_parent_id == root_id);
    OT_EXPECT(portico_ui_find(ui, stats.duplicate_id) != nullptr);

    /* Keyed identity survives reordering: the button keeps its node. */
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "Open"});
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "Save"});
    portico_ui_test_end(ui);
    const portico_ui_node *save_before = portico_ui_find(ui, save_id);
    portico_ui_begin(ui, &in);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "Save"});
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "Open"});
    portico_ui_test_end(ui);
    OT_EXPECT(save_before != nullptr && portico_ui_find(ui, save_id) == save_before);

    /* An explicit box.id always wins, and the diagnostic is frame-local. */
    portico_ui_begin(ui, &in);
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "a", .box = {.id = "k"}});
    portico_ui_test_end(ui);
    OT_EXPECT(portico_ui_find(ui, portico_ui_current_id(ui, "k")) != nullptr);
    OT_EXPECT(portico_ui_test_duplicates(ui) == 0);

    /* "##" splits the visible label from the id seed */
    portico_ui_begin(ui, &in);
    portico_ui_id ok_save = portico_ui_current_id(ui, "OK##save");
    portico_ui_id ok_discard = portico_ui_current_id(ui, "OK##discard");
    portico_ui_test_end(ui);
    OT_EXPECT(ok_save != ok_discard);

    portico_ui_release(ui);
    return OT_REPORT();
}
