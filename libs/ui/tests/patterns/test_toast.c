/* test_toast.c — bounded notification queue and its band stack (ADR-0188). */

#include "optics_test.h"
#include "ui_test.h"
#include <portico/ui/patterns.h>

#include <string.h>

static uint32_t frame(portico_ui *ui, portico_ui_toast_queue *q, float dt) {
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = dt};
    portico_ui_begin(ui, &in);
    const uint32_t n = portico_ui_toast(ui, &(portico_ui_toast_opts){.queue = q});
    portico_ui_test_end(ui);
    return n;
}

static void push(portico_ui_toast_queue *q, const char *text, portico_ui_toast_level level,
                 float duration) {
    portico_ui_toast_push(q, &(portico_ui_toast_desc){
                                 .text = text,
                                 .level = level,
                                 .duration_s = duration,
                             });
}

int main(void) {
    portico_ui *ui = nullptr;
    OT_EXPECT(portico_ui_create(nullptr, &ui) == OPTICS_GFX_OK);
    OT_EXPECT(ui != nullptr);

    portico_ui_toast_queue q = {};

    /* Push copies and stamps identity + default duration. */
    push(&q, "Saved", PORTICO_UI_TOAST_SUCCESS, 1.0f);
    OT_EXPECT(q.count == 1);
    OT_EXPECT(strcmp(q.items[0].text, "Saved") == 0);
    OT_EXPECT(q.items[0].level == PORTICO_UI_TOAST_SUCCESS);
    OT_EXPECT(q.items[0].remaining_s == 1.0f);
    OT_EXPECT(q.items[0].serial == 0);

    /* Two toasts render; one expires first and is dropped before layout. */
    push(&q, "Disk almost full", PORTICO_UI_TOAST_WARNING, 0.5f);
    OT_EXPECT(frame(ui, &q, 0.016f) == 2);

    /* The stack is a BAND_NOTIFY overlay docked bottom-right. A hit inside a
     * card resolves to the card's child, which inherits the band from the ABS
     * root at capture time; walk up to the placed ancestor. */
    portico_ui_node *hit = portico_ui_node_at(ui, (optics_gfx_point){200.0f, 261.0f});
    OT_REQUIRE(hit != nullptr);
    portico_ui_band band = PORTICO_UI_BAND_BASE;
    for (portico_ui_node *n = hit; n; n = portico_ui_node_parent(n)) {
        if (portico_ui_node_band(n) != PORTICO_UI_BAND_BASE) {
            band = portico_ui_node_band(n);
            break;
        }
    }
    OT_EXPECT(band == PORTICO_UI_BAND_NOTIFY);

    OT_EXPECT(frame(ui, &q, 0.6f) == 1); /* warning expired */
    OT_EXPECT(strcmp(q.items[0].text, "Saved") == 0);
    OT_EXPECT(frame(ui, &q, 0.5f) == 0); /* success expired */
    OT_EXPECT(q.count == 0);

    /* Capacity: a burst drops the OLDEST, never the newest. */
    push(&q, "m0", PORTICO_UI_TOAST_INFO, 10.0f);
    push(&q, "m1", PORTICO_UI_TOAST_INFO, 10.0f);
    push(&q, "m2", PORTICO_UI_TOAST_INFO, 10.0f);
    push(&q, "m3", PORTICO_UI_TOAST_INFO, 10.0f);
    push(&q, "m4", PORTICO_UI_TOAST_INFO, 10.0f);
    OT_EXPECT(q.count == PORTICO_UI_TOAST_CAPACITY);
    OT_EXPECT(strcmp(q.items[0].text, "m1") == 0);
    OT_EXPECT(strcmp(q.items[3].text, "m4") == 0);

    /* The close affordance dismisses its card. Render once so the row has a
     * rect, then click the trailing edge of the first card. The geometry is
     * read from the live tree (ADR-0194): a duplicated 46 px card height in
     * this test would silently track a stale design token. */
    OT_EXPECT(frame(ui, &q, 0.016f) == PORTICO_UI_TOAST_CAPACITY);
    portico_ui_push_id(ui, "toasts");
    portico_ui_push_id(ui, "stack");
    char card_key[48];
    snprintf(card_key, sizeof card_key, "card_%u", q.items[0].serial);
    portico_ui_push_id(ui, card_key);
    const portico_ui_id card_id = portico_ui_current_id(ui, "card");
    portico_ui_pop_id(ui);
    portico_ui_pop_id(ui);
    portico_ui_pop_id(ui);
    const portico_ui_node *card = portico_ui_find(ui, card_id);
    OT_EXPECT(card != nullptr);
    if (!card) {
        portico_ui_release(ui);
        return OT_REPORT();
    }
    const optics_gfx_rect card_rect = portico_ui_node_bounds(card);
    OT_EXPECT(card_rect.w > 0.0f && card_rect.h > 0.0f);
    const optics_gfx_point close = {card_rect.x + card_rect.w - 16.0f,
                                    card_rect.y + card_rect.h * 0.5f};
    portico_ui_input in = {.display_size = {400, 300}, .dt_seconds = 0.016f};
    in.cursor = close;
    in.mouse_pressed[PORTICO_UI_MOUSE_LEFT] = true;
    in.mouse_down[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    (void)portico_ui_toast(ui, &(portico_ui_toast_opts){.queue = &q});
    portico_ui_test_end(ui);

    in = (portico_ui_input){.display_size = {400, 300}, .dt_seconds = 0.016f};
    in.cursor = close;
    in.mouse_released[PORTICO_UI_MOUSE_LEFT] = true;
    portico_ui_begin(ui, &in);
    (void)portico_ui_toast(ui, &(portico_ui_toast_opts){.queue = &q});
    portico_ui_test_end(ui);
    OT_EXPECT(q.count == PORTICO_UI_TOAST_CAPACITY - 1);
    OT_EXPECT(strcmp(q.items[0].text, "m2") == 0);

    /* Truncation keeps UTF-8 whole: a 3-byte "€" straddling the cap is
     * dropped entirely rather than split. */
    {
        portico_ui_toast_queue u = {};
        char text[PORTICO_UI_TOAST_TEXT_MAX + 4];
        memset(text, 'x', PORTICO_UI_TOAST_TEXT_MAX - 2u);
        memcpy(text + PORTICO_UI_TOAST_TEXT_MAX - 2u, "\xe2\x82\xac", 4); /* € + NUL */
        portico_ui_toast_push(&u, &(portico_ui_toast_desc){.text = text});
        OT_EXPECT(strlen(u.items[0].text) == PORTICO_UI_TOAST_TEXT_MAX - 2u);
    }

    /* Contract: null queue/text is inert. */
    portico_ui_toast_push(nullptr, &(portico_ui_toast_desc){.text = "x"});
    portico_ui_toast_push(&q, nullptr);
    portico_ui_toast_push(&q, &(portico_ui_toast_desc){.text = ""});
    OT_EXPECT(portico_ui_toast(nullptr, nullptr) == 0);

    portico_ui_release(ui);
    return OT_REPORT();
}
