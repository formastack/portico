/*
 * hello_app.c — canonical minimal Portico GUI application (ADR-0171).
 *
 * Demonstrates:
 *   - Launching a native window with portico_app_run (following the system theme);
 *   - Immediate-mode layout and interactive state with portico_ui;
 *   - Handling keyboard input (Esc to close).
 */

#include <portico/app.h>
#include <portico/ui.h>

#include <stdio.h>

static void build(portico_ui *ui, const portico_ui_input *in, void *user) {
    int *clicks = user;

    for (uint32_t k = 0; k < in->key_count; k++) {
        if (in->keys[k].pressed && in->keys[k].key == PORTICO_UI_KEY_ESCAPE) {
            portico_app_quit();
            return;
        }
    }

    portico_ui_column_begin(ui, &(portico_ui_layout_opts){
                                    .box = {.flex = 1.0f},
                                    .padding = portico_ui_insets_all(32),
                                    .gap = 16,
                                    .align = PORTICO_UI_CENTER,
                                    .cross = PORTICO_UI_CENTER,
                                });

    portico_ui_label(ui, &(portico_ui_label_opts){
                             .text = "Hello, Portico!",
                             .size = 28.0f,
                             .weight = 650.0f,
                         });

    char count[64];
    snprintf(count, sizeof count, "Clicked %d %s", *clicks, *clicks == 1 ? "time" : "times");
    portico_ui_label(ui, &(portico_ui_label_opts){.text = count, .size = 15.0f});

    if (portico_ui_button(ui,
                          &(portico_ui_button_opts){
                              .label = "Click me",
                              .variant = PORTICO_UI_BUTTON_PRIMARY,
                          })
            .clicked) {
        (*clicks)++;
    }

    portico_ui_close(ui);
}

int main(void) {
    int clicks = 0;
    return portico_app_run(&(portico_app_opts){
        .title = "Hello, Portico",
        .app_id = "org.portico.getting-started.hello-app",
        .width = 400,
        .height = 240,
        .build = build,
        .user = &clicks,
    });
}
