/* test_user_widget_kind.c — the host-reserved widget-kind range (ADR-0073). */

#include "optics_test.h"
#include "ui_test.h"

#include <portico/ui.h>

#include <stdint.h>
#include <string.h>

/* The host's composite widget kind — inside the reserved range. */
#define MY_DIAL_KIND ((portico_ui_widget_kind)(PORTICO_UI_WIDGET_KIND_USER_BASE + 7))

static int dial_emissions = 0;
static void *last_user = nullptr;
static portico_ui_widget_kind last_kind = PORTICO_UI_WIDGET_BUTTON;

static portico_ui_node *node_of(portico_ui *ui, const char *id) {
    (void)id;
    return portico_ui_root(ui);
}

static void dial_skin(portico_ui *ui, portico_ui_node *n, const portico_ui_widget_record *rec,
                      void *user) {
    (void)ui;
    (void)n;
    dial_emissions++;
    last_user = user;
    last_kind = rec->kind;
}

static void my_dial(portico_ui *ui, const char *id) {
    portico_ui_response r = portico_ui_pressable_begin(
        ui, &(portico_ui_pressable_opts){.label = "Dial", .layout = {.box = {.id = id}}});
    (void)r;
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "12"});
    portico_ui_close(ui);
    portico_ui_widget_record rec = {};
    rec.bounds = (optics_gfx_rect){0, 0, 120, 120};
    rec.content.label = "Dial";
    portico_ui_skin_emit_user(ui, &(portico_ui_skin_emit_user_opts){
                                      .node = node_of(ui, id), .kind = MY_DIAL_KIND, .rec = rec});
}

int main(void) {
    OT_EXPECT((uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE == 0x40000000u);
    OT_EXPECT((uint32_t)PORTICO_UI_WIDGET_KIND_COUNT < (uint32_t)PORTICO_UI_WIDGET_KIND_USER_BASE);

    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    portico_ui_set_skin_userdata(ui, MY_DIAL_KIND, dial_skin, (void *)0xC0FFEE);
    portico_ui_begin(ui, nullptr);
    my_dial(ui, "dial");
    portico_ui_test_end(ui);
    OT_EXPECT(dial_emissions == 1);
    OT_EXPECT(last_user == (void *)0xC0FFEE);
    OT_EXPECT(last_kind == MY_DIAL_KIND);

    portico_ui_begin(ui, nullptr);
    portico_ui_button(ui, &(portico_ui_button_opts){.label = "OK"});
    portico_ui_test_end(ui);
    OT_EXPECT(dial_emissions == 1);

    portico_ui_set_skin_userdata(ui, MY_DIAL_KIND, nullptr, nullptr);
    portico_ui_begin(ui, nullptr);
    my_dial(ui, "dial");
    portico_ui_test_end(ui);
    OT_EXPECT(dial_emissions == 1);

    portico_ui_skin_emit_user(ui, &(portico_ui_skin_emit_user_opts){
                                      .node = portico_ui_root(ui),
                                      .kind = PORTICO_UI_WIDGET_BUTTON,
                                      .rec = (portico_ui_widget_record){},
                                  });
    OT_EXPECT(dial_emissions == 1);

    portico_ui_skin_emit_user(ui, &(portico_ui_skin_emit_user_opts){
                                      .node = nullptr,
                                      .kind = MY_DIAL_KIND,
                                      .rec = (portico_ui_widget_record){},
                                  });
    OT_EXPECT(dial_emissions == 1);

    portico_ui_release(ui);
    printf("user_widget_kind: %d checks, %d failures\n", OT_CHECKS(), OT_FAILURES());
    return OT_FAILURES() ? 1 : 0;
}
