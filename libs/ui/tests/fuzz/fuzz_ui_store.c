/* fuzz_ui_store.c — exercise the ui retained store under random churn.
 *
 * Reads the input as a sequence of (op, scope_index) operations:
 *   op = byte % 4
 *     0 = portico_ui_begin/portico_ui_end frame (drives the GC; leaving nodes expire)
 *     1 = touch a widget id (creates or refreshes a node)
 *     2 = touch a container id + child widget (exercises parent linking)
 *     3 = no-op (advances frame time only)
 *
 * The harness asserts only that the calls terminate and the ui context
 * remains intact between frames. Real bugs (heap corruption, use-after-free
 * in the store, double-free in the GC) are caught by ASAN when built with
 * -Db_sanitize=address.
 *
 * Limitation: every widget gets a fresh id, so no population survives
 * across frames and hysteresis-gated paths (the shrink dwell) are out of
 * reach. fuzz_ui_store_model.c covers those, with a reference model. */

#include <portico/ui.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const portico_ui_input FRAME0 = {
    .display_size = {1024, 768},
    .dt_seconds = 0.016f,
};

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    portico_ui *ui = nullptr;
    if (portico_ui_create(&(portico_ui_desc){}, &ui) != OPTICS_GFX_OK)
        return 0;

    uint32_t scope_counter = 0;
    for (size_t i = 0; i < size; i++) {
        uint8_t b = data[i];
        uint8_t op = b & 0x03u;

        switch (op) {
        case 0: {
            /* end current frame, begin next */
            portico_ui_end(ui);
            portico_ui_begin(ui, &FRAME0);
            break;
        }
        case 1: {
            /* widget: derive a stable label from the input position */
            char label[32];
            uint32_t n = (uint32_t)snprintf(label, sizeof label, "w%u",
                                            (unsigned)(scope_counter++ & 0xFFFF));
            (void)n;
            portico_ui_button(ui, &(portico_ui_button_opts){.label = label});
            break;
        }
        case 2: {
            /* container + child */
            char clabel[32], wlabel[32];
            uint32_t cs = scope_counter++;
            snprintf(clabel, sizeof clabel, "c%u", (unsigned)(cs & 0xFFFF));
            snprintf(wlabel, sizeof wlabel, "w%u", (unsigned)((cs + 1) & 0xFFFF));
            portico_ui_column_begin(ui, &(portico_ui_layout_opts){.box = {.id = clabel}});
            portico_ui_button(ui, &(portico_ui_button_opts){.label = wlabel});
            portico_ui_column_end(ui);
            break;
        }
        default:
            break;
        }

        portico_ui_stats stats = {};
        if (portico_ui_get_stats(ui, &stats) && (stats.overflow & PORTICO_UI_OVERFLOW_ARENA))
            break; /* arena exhausted; stop pushing more state */
    }

    portico_ui_end(ui);
    portico_ui_release(ui);
    return 0;
}
