/* test_reconcile.c — phase transitions: enter/stable/leave/reap (ADR-0004). */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_input in = {.display_size = {200, 100}, .dt_seconds = 0.016f};

    /* frame 1: button enters */
    portico_ui_begin(ui, &in);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_test_end(ui);
    portico_ui_id id = portico_ui_get_response(ui).id;
    OT_EXPECT(id != 0);
    portico_ui_node *n = portico_ui_find(ui, id);
    OT_EXPECT(n != nullptr);
    OT_EXPECT(portico_ui_node_phase_of(n) == PORTICO_UI_NODE_ENTERING);

    /* frame 2: stable */
    portico_ui_begin(ui, &in);
    (void)portico_ui_button(ui, &(portico_ui_button_opts){.label = "A"});
    portico_ui_test_end(ui);
    n = portico_ui_find(ui, id);
    OT_EXPECT(n != nullptr);
    OT_EXPECT(portico_ui_node_phase_of(n) == PORTICO_UI_NODE_STABLE);

    /* frame 3: leave (not built) */
    portico_ui_begin(ui, &in);
    portico_ui_test_end(ui);
    n = portico_ui_find(ui, id);
    OT_EXPECT(n != nullptr); /* still in grace window */
    OT_EXPECT(portico_ui_node_phase_of(n) == PORTICO_UI_NODE_LEAVING);

    /* stay absent until reaped */
    bool found_before_reap = false;
    for (int f = 0; f < 20; f++) {
        portico_ui_begin(ui, &in);
        portico_ui_test_end(ui);
        if (portico_ui_find(ui, id))
            found_before_reap = true;
    }
    OT_EXPECT(found_before_reap);                  /* grace kept it for a while */
    OT_EXPECT(portico_ui_find(ui, id) == nullptr); /* eventually reaped */

    portico_ui_release(ui);
    return OT_REPORT();
}
