/*
 * widget_gallery/page_controls.c — Core interactive controls & text editing.
 */

#include "gallery.h"

#include <stdio.h>
#include <string.h>

void wg_page_controls(portico_ui *ui, const ds_palette *p, wg_app *app) {
    ds_page_header(ui, p, "Controls",
                   "Buttons, toggles, sliders, segmented controls, and IME-aware text editing.");

    /* Buttons */
    ds_card_begin(ui, p, "Buttons", "Primary, default, subtle, and disabled action hierarchy.");
    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    if (portico_ui_button(ui,
                          &(portico_ui_button_opts){
                              .label = "Primary Action",
                              .variant = PORTICO_UI_BUTTON_PRIMARY,
                          })
            .clicked) {
        app->primary_clicks++;
    }
    if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "Secondary"}).clicked) {
        app->primary_clicks = 0;
    }
    portico_ui_button(ui, &(portico_ui_button_opts){
                              .label = "Subtle",
                              .variant = PORTICO_UI_BUTTON_SUBTLE,
                          });
    portico_ui_button(ui, &(portico_ui_button_opts){
                              .label = "Disabled",
                              .box = {.disabled = true},
                          });
    portico_ui_close(ui);

    char click_msg[64];
    snprintf(click_msg, sizeof click_msg, "Primary action triggered %d time%s.",
             app->primary_clicks, app->primary_clicks == 1 ? "" : "s");
    portico_ui_label(ui,
                     &(portico_ui_label_opts){
                         .text = click_msg,
                         .size = (float)DS_TYPE_CAPTION,
                         .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_secondary}},
                     });
    ds_card_end(ui);

    /* Toggles & Segmented Control */
    ds_card_begin(ui, p, "Selection & Toggles", "Checkboxes and exclusive segmented choices.");
    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_XL, .cross = PORTICO_UI_CENTER});
    portico_ui_checkbox(
        ui, &(portico_ui_checkbox_opts){.label = "Auto-save drafts", .value = &app->opt_autosave});
    portico_ui_checkbox(
        ui, &(portico_ui_checkbox_opts){.label = "Display VSync pacing", .value = &app->opt_vsync});
    portico_ui_checkbox(
        ui, &(portico_ui_checkbox_opts){.label = "Diagnostics", .value = &app->opt_telemetry});
    portico_ui_close(ui);

    static const portico_ui_segmented_item density_items[3] = {
        {.label = "Compact"},
        {.label = "Comfortable"},
        {.label = "Spacious"},
    };
    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    portico_ui_label(ui,
                     &(portico_ui_label_opts){
                         .text = "Density",
                         .size = (float)DS_TYPE_BODY,
                         .box = {.width = 96.0f,
                                 .style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_secondary}},
                     });
    portico_ui_segmented_control(ui, &(portico_ui_segmented_opts){
                                         .id = "wg_density_seg",
                                         .items = density_items,
                                         .item_count = 3,
                                         .selected_index = &app->density_idx,
                                     });
    portico_ui_close(ui);
    ds_card_end(ui);

    /* Sliders */
    ds_card_begin(ui, p, "Continuous Sliders", "Pointer drag and keyboard fine adjustment.");
    char exp_str[32], con_str[32];
    snprintf(exp_str, sizeof exp_str, "%.2f EV", app->exposure);
    snprintf(con_str, sizeof con_str, "%.2fx", app->contrast);

    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Exposure", .box = {.width = 96.0f}});
    portico_ui_slider(ui, &(portico_ui_slider_opts){
                              .box = {.id = "wg_exposure", .flex = 1.0f},
                              .value = &app->exposure,
                              .min = -2.0f,
                              .max = 2.0f,
                          });
    portico_ui_label(ui,
                     &(portico_ui_label_opts){
                         .text = exp_str,
                         .box = {.width = 64.0f,
                                 .style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_secondary}},
                     });
    portico_ui_close(ui);

    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Contrast", .box = {.width = 96.0f}});
    portico_ui_slider(ui, &(portico_ui_slider_opts){
                              .box = {.id = "wg_contrast", .flex = 1.0f},
                              .value = &app->contrast,
                              .min = 0.5f,
                              .max = 2.0f,
                          });
    portico_ui_label(ui,
                     &(portico_ui_label_opts){
                         .text = con_str,
                         .box = {.width = 64.0f,
                                 .style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_secondary}},
                     });
    portico_ui_close(ui);
    ds_card_end(ui);

    /* Text Editing */
    ds_card_begin(ui, p, "Text Input",
                  "Native clipboard, caret selection, and platform IME composition. A field "
                  "owns its whole shape: a leading glyph, a pill radius, one viewport.");
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "wg_note_edit", .height = 38.0f},
                                .buf = app->note_buf,
                                .cap = sizeof app->note_buf,
                                .placeholder = "Type text here...",
                            });
    /* The same widget as a search field: the glyph is inside the field's own
     * chrome and comes out of the text viewport, so nothing is composed around
     * it (ADR-0196). The magnifier is a runtime icon, registered once. */
    static const portico_ui_icon_cmd search_cmds[] = {
        {PORTICO_UI_ICON_CMD_CIRCLE, {0, 0, 0}, {10.5f, 10.5f, 6.5f}},
        {PORTICO_UI_ICON_CMD_MOVE, {0, 0, 0}, {15.4f, 15.4f}},
        {PORTICO_UI_ICON_CMD_LINE, {0, 0, 0}, {20.0f, 20.0f}},
    };
    if (app->search_icon == PORTICO_UI_ICON_NONE) {
        app->search_icon =
            portico_ui_icon_register(ui, &(portico_ui_icon_desc){
                                             .cmds = search_cmds,
                                             .count = sizeof search_cmds / sizeof search_cmds[0],
                                             .paint = PORTICO_UI_ICON_PAINT_STROKE,
                                         });
    }
    portico_ui_textedit(ui, &(portico_ui_textedit_opts){
                                .box = {.id = "wg_search_edit",
                                        .height = 38.0f,
                                        .style = {.fields = PORTICO_UI_STYLE_CORNER_RADIUS,
                                                  .corner_radius = 19.0f}},
                                .buf = app->search_buf,
                                .cap = sizeof app->search_buf,
                                .placeholder = "Search the gallery",
                                .leading_icon = app->search_icon,
                                .leading_icon_size = 15.0f,
                            });
    char len_msg[48];
    snprintf(len_msg, sizeof len_msg, "%zu / %zu bytes", strlen(app->note_buf),
             sizeof app->note_buf - 1);
    portico_ui_label(ui, &(portico_ui_label_opts){
                             .text = len_msg,
                             .size = (float)DS_TYPE_CAPTION,
                             .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_muted}},
                         });
    ds_card_end(ui);

    /* Feedback & Choice: the determinate progress bar, the combobox and the
     * toast queue (ADR-0188 components, all driven by real state). */
    ds_card_begin(ui, p, "Feedback & Choice",
                  "Progress is read-only and announced; the combobox is a descriptor; a "
                  "notification is a queued toast.");
    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Exposure", .box = {.width = 96.0f}});
    (void)portico_ui_progress(ui, &(portico_ui_progress_opts){
                                      .box = {.id = "wg_progress", .flex = 1.0f},
                                      .value = (app->exposure + 2.0f) * 0.25f,
                                      .label = "Exposure",
                                  });
    portico_ui_close(ui);

    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    portico_ui_label(ui, &(portico_ui_label_opts){.text = "Density", .box = {.width = 96.0f}});
    static const portico_ui_combobox_item combo_density_items[3] = {
        {.label = "Compact"},
        {.label = "Comfortable"},
        {.label = "Spacious"},
    };
    (void)portico_ui_combobox(ui, &(portico_ui_combobox_opts){
                                      .id = "wg_density_combo",
                                      .items = combo_density_items,
                                      .item_count = 3,
                                      .selected = &app->combo_choice,
                                      .placeholder = "Choose a density",
                                      .box = {.width = 180.0f, .flex = 1.0f},
                                  });
    portico_ui_close(ui);

    portico_ui_row_begin(ui,
                         &(portico_ui_layout_opts){.gap = DS_SPACE_MD, .cross = PORTICO_UI_CENTER});
    if (portico_ui_button(ui, &(portico_ui_button_opts){.label = "Notify me"}).clicked) {
        portico_ui_toast_push(&app->toasts, &(portico_ui_toast_desc){
                                                .text = "Settings saved",
                                                .level = PORTICO_UI_TOAST_SUCCESS,
                                                .duration_s = 3.0f,
                                            });
        portico_app_request_frame();
    }
    (void)portico_ui_badge(ui, &(portico_ui_badge_opts){
                                   .text = "Beta",
                                   .tone = p->accent,
                                   .quiet = true,
                               });
    portico_ui_label(ui, &(portico_ui_label_opts){
                             .size = (float)DS_TYPE_CAPTION,
                             .text = "queued toast, dismissed after 3 s",
                             .box = {.style = {.fields = PORTICO_UI_STYLE_FG, .fg = p->text_muted}},
                         });
    portico_ui_close(ui);
    ds_card_end(ui);
}
