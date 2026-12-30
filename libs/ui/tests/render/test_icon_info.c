/*
 * test_icon_info.c — portico_ui_icon_info() public read access to built-in and
 * per-context registered vector icons.
 */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui.h>
#include <portico/ui/icon.h>

static const portico_ui_icon_cmd k_box_cmds[] = {
    {.kind = PORTICO_UI_ICON_CMD_RECT, .params = {4.0f, 4.0f, 16.0f, 16.0f}},
};

static void test_builtin_ids_resolve(void) {
    const portico_ui_icon_id ids[] = {
        PORTICO_UI_ICON_CHEVRON_UP,    PORTICO_UI_ICON_CHEVRON_DOWN, PORTICO_UI_ICON_CHEVRON_LEFT,
        PORTICO_UI_ICON_CHEVRON_RIGHT, PORTICO_UI_ICON_CHECK,
    };
    for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++) {
        const portico_ui_icon_desc *d = portico_ui_icon_info(nullptr, ids[i]);
        OT_EXPECT(d != nullptr);
        OT_EXPECT(d->count == 3u);
        OT_EXPECT(d->cmds != nullptr);
        OT_EXPECT(d->paint == PORTICO_UI_ICON_PAINT_STROKE);
    }
}

static void test_invalid_id_is_null(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui) == OPTICS_GFX_OK);

    OT_EXPECT(portico_ui_icon_info(ui, PORTICO_UI_ICON_NONE) == nullptr);
    OT_EXPECT(portico_ui_icon_info(ui, PORTICO_UI_ICON_BUILTIN_COUNT) == nullptr);
    OT_EXPECT(portico_ui_icon_info(ui, (portico_ui_icon_id)0x99990001u) == nullptr);

    portico_ui_release(ui);
}

static void test_runtime_registered_id_resolves_and_unregisters(void) {
    portico_ui *ui_a = nullptr;
    portico_ui *ui_b = nullptr;
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui_a) == OPTICS_GFX_OK);
    OT_EXPECT(portico_ui_create(&(portico_ui_desc){}, &ui_b) == OPTICS_GFX_OK);

    portico_ui_icon_id id = portico_ui_icon_register(ui_a, &(portico_ui_icon_desc){
                                                               .cmds = k_box_cmds,
                                                               .count = 1u,
                                                               .paint = PORTICO_UI_ICON_PAINT_FILL,
                                                           });
    OT_EXPECT(id != PORTICO_UI_ICON_NONE);

    const portico_ui_icon_desc *d = portico_ui_icon_info(ui_a, id);
    OT_EXPECT(d != nullptr);
    OT_EXPECT(d->count == 1u);
    OT_EXPECT(d->paint == PORTICO_UI_ICON_PAINT_FILL);
    /* Strictly per-context: ui_b does not see ui_a's icon. */
    OT_EXPECT(portico_ui_icon_info(ui_b, id) == nullptr);
    OT_EXPECT(portico_ui_icon_info(nullptr, id) == nullptr);

    /* Unregister invalidates the old generational handle; re-registering gets a new handle. */
    portico_ui_icon_unregister(ui_a, id);
    OT_EXPECT(portico_ui_icon_info(ui_a, id) == nullptr);

    portico_ui_icon_id id2 =
        portico_ui_icon_register(ui_a, &(portico_ui_icon_desc){
                                           .cmds = k_box_cmds,
                                           .count = 1u,
                                           .paint = PORTICO_UI_ICON_PAINT_STROKE,
                                       });
    OT_EXPECT(id2 != PORTICO_UI_ICON_NONE);
    OT_EXPECT(id2 != id);
    OT_EXPECT(portico_ui_icon_info(ui_a, id) == nullptr);
    OT_EXPECT(portico_ui_icon_info(ui_a, id2) != nullptr);

    portico_ui_release(ui_b);
    portico_ui_release(ui_a);
}

int main(void) {
    test_builtin_ids_resolve();
    test_invalid_id_is_null();
    test_runtime_registered_id_resolves_and_unregisters();
    return OT_REPORT();
}
