/*
 * widget_gallery/page_overlays_dnd.c — Popup menus, modals, and drag-and-drop.
 */

#include "gallery.h"

#include <stdio.h>
#include <string.h>

void wg_page_overlays_dnd(portico_ui *ui, const ds_palette *p, wg_app *app) {
    ds_page_header(ui, p, "Overlays & Drag-and-Drop",
                   "Z-banded popups, centered modal dialogs, and native drag-and-drop targets.");

    /* Overlays */
    ds_card_begin(ui, p, "Popup Menu & Modal Dialog",
                  "Anchored popup menu in POPUP band and centered modal in MODAL band.");
    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    portico_ui_response menu_btn =
        portico_ui_button(ui, &(portico_ui_button_opts){.label = "Open Context Menu",
                                                        .variant = PORTICO_UI_BUTTON_PRIMARY});
    if (menu_btn.clicked) {
        app->menu_anchor = menu_btn.rect;
        portico_ui_place_toggle(ui, "wg_popup_menu");
    }
    if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "Open Modal Dialog"}).clicked) {
        portico_ui_place_open(ui, "wg_modal_dialog");
    }
    portico_ui_close(ui);

    char action_msg[96];
    snprintf(action_msg, sizeof action_msg, "Last overlay action: %s", app->last_menu_action);
    portico_ui_label(ui,
                     &(portico_ui_label_opts){
                         .text = action_msg,
                         .size = (float)DS_TYPE_CAPTION,
                         .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_secondary}},
                     });
    ds_card_end(ui);

    /* Popup menu overlay */
    static const portico_ui_menu_item MENU_ITEMS[4] = {
        {.label = "Duplicate Item", .shortcut = "Ctrl+D"},
        {.label = "Inspect Semantics", .shortcut = "Ctrl+I"},
        {.is_separator = true},
        {.label = "Reset Selection", .shortcut = "Ctrl+R"},
    };
    int32_t picked = portico_ui_popup_menu(ui, &(portico_ui_menu_opts){
                                                   .id = "wg_popup_menu",
                                                   .anchor = app->menu_anchor,
                                                   .items = MENU_ITEMS,
                                                   .item_count = 4,
                                                   .width = 220.0f,
                                               });
    if (picked >= 0 && picked < 4 && MENU_ITEMS[picked].label) {
        snprintf(app->last_menu_action, sizeof app->last_menu_action, "%s",
                 MENU_ITEMS[picked].label);
    }

    /* Centered modal overlay */
    portico_ui_style modal_st = PORTICO_UI_STYLE_INIT;
    modal_st.fields = PORTICO_UI_STYLE_BG | PORTICO_UI_STYLE_BORDER |
                      PORTICO_UI_STYLE_BORDER_WIDTH | PORTICO_UI_STYLE_CORNER_RADIUS;
    modal_st.bg = p->card_bg;
    modal_st.border = p->accent_border;
    modal_st.border_width = 1.0f;
    modal_st.corner_radius = 12.0f;

    if (portico_ui_place_begin(
            ui, &(portico_ui_place_opts){
                    .band = PORTICO_UI_BAND_MODAL,
                    .mode = PORTICO_UI_PLACE_CENTERED,
                    .transient = true,
                    .interactive = true,
                    .layout = {.box = {.id = "wg_modal_dialog", .width = 380.0f, .style = modal_st},
                               .padding = portico_ui_insets_all(DS_SPACE_XL),
                               .gap = DS_SPACE_MD}})) {
        portico_ui_label(ui, &(portico_ui_label_opts){
                                 .text = "Confirm Workspace Reset",
                                 .size = (float)DS_TYPE_CARD_TITLE,
                                 .weight = 650.0f,
                             });
        portico_ui_label(
            ui, &(portico_ui_label_opts){
                    .text = "Modals render in PORTICO_UI_BAND_MODAL and dismiss cleanly on Escape "
                            "or outside click.",
                    .size = (float)DS_TYPE_BODY,
                    .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_secondary}},
                });
        /* Trailing button group: the row's main-axis alignment pushes the
         * pair to the dialog edge. A flex modifier here would expand the
         * Cancel button itself instead of inserting a spacer. */
        portico_ui_row_begin(
            ui, &(portico_ui_layout_opts){.gap = DS_SPACE_SM, .align = PORTICO_UI_END});
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "Cancel",
                                                            .variant = PORTICO_UI_BUTTON_SUBTLE})
                .clicked) {
            snprintf(app->last_menu_action, sizeof app->last_menu_action, "Modal cancelled");
            portico_ui_place_close(ui, "wg_modal_dialog");
        }
        if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "Confirm",
                                                            .variant = PORTICO_UI_BUTTON_PRIMARY})
                .clicked) {
            snprintf(app->last_menu_action, sizeof app->last_menu_action, "Modal confirmed");
            portico_ui_place_close(ui, "wg_modal_dialog");
        }
        portico_ui_close(ui);
        portico_ui_place_end(ui);
    }

    /* Drag and drop */
    ds_card_begin(ui, p, "Drag & Drop",
                  "Drag the source pill into the drop zone below (or drop text from another app).");
    portico_ui_response src = portico_ui_button(ui, &(portico_ui_button_opts){
                                                        .box = {.id = "wg_dnd_src"},
                                                        .label = "Drag me: portico-ui-payload",
                                                    });
    const char *payload = "portico-ui-payload";
    portico_ui_dnd_source(ui, &(portico_ui_dnd_source_desc){
                                  .id = src.id,
                                  .text = payload,
                                  .text_len = strlen(payload),
                                  .actions = 1u | 2u,
                                  .preview_rect = src.rect,
                              });

    portico_ui_style drop_st = PORTICO_UI_STYLE_INIT;
    drop_st.fields = PORTICO_UI_STYLE_BG | PORTICO_UI_STYLE_BORDER | PORTICO_UI_STYLE_BORDER_WIDTH |
                     PORTICO_UI_STYLE_CORNER_RADIUS;
    drop_st.bg = p->subtle_bg;
    drop_st.border = p->card_border;
    drop_st.border_width = 1.0f;
    drop_st.corner_radius = 10.0f;

    portico_ui_response drop_box = portico_ui_pressable_begin(
        ui, &(portico_ui_pressable_opts){
                .layout = {.box = {.id = "wg_dnd_target", .height = 68.0f, .style = drop_st},
                           .padding = portico_ui_insets_all(DS_SPACE_LG)}});
    char drop_msg[160];
    snprintf(drop_msg, sizeof drop_msg, "Drop target (%d received): %s", app->drop_count,
             app->last_drop_payload);
    portico_ui_label(ui,
                     &(portico_ui_label_opts){
                         .text = drop_msg,
                         .size = (float)DS_TYPE_BODY,
                         .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_secondary}},
                     });
    portico_ui_pressable_end(ui);

    portico_ui_dnd_drop_info info = {};
    if (portico_ui_dnd_drop_target(ui,
                                   &(portico_ui_dnd_drop_target_opts){
                                       .id = drop_box.id,
                                       .accepted_actions = 1u | 2u,
                                       .out_info = &info,
                                   }) &&
        info.is_dropped) {
        char buf[128] = {};
        uint32_t n = portico_ui_take_drop(
            ui, &(portico_ui_take_drop_opts){.dst = buf, .cap = (uint32_t)sizeof(buf) - 1u});
        if (n > 0) {
            buf[n] = '\0';
            snprintf(app->last_drop_payload, sizeof app->last_drop_payload, "%s", buf);
        }
        app->drop_count++;
    }
    ds_card_end(ui);
}
