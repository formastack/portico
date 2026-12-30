/* test_combobox.c — trigger + popup exclusive choice (ADR-0188). */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui/patterns.h>

#include <string.h>

static const portico_ui_input IN0 = {.display_size = {400, 300}, .dt_seconds = 0.016f};

static const portico_ui_combobox_item ITEMS[] = {
    {.label = "Alpha"},
    {.label = "Beta", .disabled = true},
    {.label = "Gamma"},
};
#define ITEM_COUNT ((uint32_t)(sizeof ITEMS / sizeof ITEMS[0]))

static bool searchable;

static portico_ui_combobox_result frame(portico_ui *ui, int32_t *selected,
                                        const portico_ui_input *in) {
    portico_ui_begin(ui, in);
    const portico_ui_combobox_opts opts = {.id = "cb",
                                           .items = ITEMS,
                                           .item_count = ITEM_COUNT,
                                           .selected = selected,
                                           .placeholder = "Choose…",
                                           .box = {.width = 180.0f, .height = 32.0f}};
    const portico_ui_combobox_result r =
        searchable ? portico_ui_search_select(
                         ui, &(portico_ui_search_select_opts){.combo = opts,
                                                              .label = "Letter",
                                                              .search_hint = "Search",
                                                              .empty_text = "No results"})
                   : portico_ui_combobox(ui, &opts);
    portico_ui_test_end(ui);
    return r;
}

/* A real press/release pair: the click lands on the release frame, exactly as
 * a pointer does. */
static portico_ui_combobox_result click(portico_ui *ui, int32_t *selected, optics_gfx_point p) {
    portico_ui_input in = IN0;
    in.cursor = p;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    (void)frame(ui, selected, &in);

    in = IN0;
    in.cursor = p;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    return frame(ui, selected, &in);
}

static portico_ui_combobox_result key_frame(portico_ui *ui, int32_t *selected, int key) {
    portico_ui_input in = IN0;
    in.key_count = 1;
    in.keys[0] = (portico_ui_key_event){.key = key, .pressed = true};
    return frame(ui, selected, &in);
}

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(ui != nullptr);

    int32_t selected = -1;

    /* Frame 1: closed, nothing selected, trigger laid out. */
    portico_ui_combobox_result r = frame(ui, &selected, &IN0);
    OT_EXPECT(r.id != 0);
    OT_EXPECT(!r.open);
    OT_EXPECT(!r.changed);
    OT_EXPECT(selected == -1);
    /* One settle frame: the trigger's arranged rect is last frame's answer. */
    r = frame(ui, &selected, &IN0);
    const optics_gfx_rect trigger = r.trigger;
    OT_EXPECT(trigger.w > 0.0f && trigger.h > 0.0f);
    const optics_gfx_point center = {trigger.x + trigger.w * 0.5f, trigger.y + trigger.h * 0.5f};

    /* Click to open. */
    r = click(ui, &selected, center);
    OT_EXPECT(r.open);

    /* A press inside the owner must survive until release toggles the menu. */
    r = click(ui, &selected, center);
    OT_EXPECT(!r.open);
    OT_EXPECT(!r.changed);
    OT_EXPECT(selected == -1);
    OT_EXPECT(click(ui, &selected, center).open);
    (void)click(ui, &selected, (optics_gfx_point){380, 280});
    OT_EXPECT(!frame(ui, &selected, &IN0).open);
    OT_EXPECT(click(ui, &selected, center).open);

    /* Down skips the disabled row, Enter commits it and closes. */
    r = key_frame(ui, &selected, PORTICO_UI_KEY_DOWN);
    r = key_frame(ui, &selected, PORTICO_UI_KEY_RETURN);
    OT_EXPECT(selected == 0); /* Alpha */
    OT_EXPECT(!r.open);
    OT_EXPECT(r.changed);

    /* Reopen; Down from Alpha must skip Beta (disabled) to Gamma. */
    r = click(ui, &selected, center);
    r = key_frame(ui, &selected, PORTICO_UI_KEY_DOWN);
    r = key_frame(ui, &selected, PORTICO_UI_KEY_RETURN);
    OT_EXPECT(selected == 2);
    OT_EXPECT(!r.open);

    /* Up from Gamma wraps past the disabled row back to Alpha. */
    OT_EXPECT(click(ui, &selected, center).open);
    (void)key_frame(ui, &selected, PORTICO_UI_KEY_UP);
    (void)key_frame(ui, &selected, PORTICO_UI_KEY_RETURN);
    OT_EXPECT(selected == 0);

    /* Picking with the mouse: the first row sits one padding step below the
     * trigger and is 28 logical px tall. */
    OT_EXPECT(click(ui, &selected, center).open);
    const optics_gfx_point row0 = {trigger.x + 20.0f, trigger.y + trigger.h + 18.0f};
    r = click(ui, &selected, row0);
    OT_EXPECT(!r.open);
    OT_EXPECT(selected == 0);

    /* Escape is the engine's dismissal pass: the popup closes without the
     * host tracking open state. */
    OT_EXPECT(click(ui, &selected, center).open);
    (void)key_frame(ui, &selected, PORTICO_UI_KEY_ESCAPE);
    r = frame(ui, &selected, &IN0);
    OT_EXPECT(!r.open);
    OT_EXPECT(selected == 0); /* dismissal never commits */

    /* An out-of-range selection is clamped to the last row. */
    selected = 99;
    r = frame(ui, &selected, &IN0);
    OT_EXPECT(selected == (int32_t)ITEM_COUNT - 1);
    OT_EXPECT(!r.changed);

    searchable = true;
    selected = 0;
    OT_EXPECT(click(ui, &selected, center).open);
    OT_EXPECT(!click(ui, &selected, center).open);
    OT_EXPECT(click(ui, &selected, center).open);
    portico_ui_input query = IN0;
    strcpy(query.text_utf8, "mM");
    OT_EXPECT(frame(ui, &selected, &query).open);
    OT_EXPECT(key_frame(ui, &selected, PORTICO_UI_KEY_RETURN).changed);
    OT_EXPECT(selected == 2);
    OT_EXPECT(click(ui, &selected, center).open);
    (void)key_frame(ui, &selected, PORTICO_UI_KEY_UP);
    OT_EXPECT(key_frame(ui, &selected, PORTICO_UI_KEY_RETURN).changed);
    OT_EXPECT(selected == 0);
    OT_EXPECT(click(ui, &selected, center).open);
    strcpy(query.text_utf8, "missing");
    OT_EXPECT(frame(ui, &selected, &query).open);
    OT_EXPECT(key_frame(ui, &selected, PORTICO_UI_KEY_RETURN).open);
    OT_EXPECT(!key_frame(ui, &selected, PORTICO_UI_KEY_ESCAPE).open);
    OT_EXPECT(selected == 0);
    OT_EXPECT(click(ui, &selected, center).open);
    (void)click(ui, &selected, (optics_gfx_point){380, 280});
    OT_EXPECT(!frame(ui, &selected, &IN0).open);

    portico_ui_release(ui);
    return OT_REPORT();
}
