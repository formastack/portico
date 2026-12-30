/* announce.c — the live-region channel (ADR-0191).
 *
 * A fixed ring in the context: queueing and draining are allocation-free, and
 * the host decides which platform transport (if any) turns an announcement
 * into speech. The library never guesses a protocol.
 */

#include "../internal.h"
#include <portico/ui.h>

#include <string.h>

static_assert(PORTICO_UI_ANNOUNCE_SLOTS <= UINT8_MAX, "ring indices are uint8_t");

PORTICO_UI_API void portico_ui_announce(portico_ui *ui, const portico_ui_announce_opts *opts) {
    if (!ui || !opts || !opts->text || !opts->text[0])
        return;

    /* Full ring: drop the oldest, keep the newest. */
    if (ui->announce_count >= PORTICO_UI_ANNOUNCE_SLOTS) {
        ui->announce_head = (uint8_t)((ui->announce_head + 1u) % PORTICO_UI_ANNOUNCE_SLOTS);
        ui->announce_count--;
    }
    const uint8_t slot =
        (uint8_t)((ui->announce_head + ui->announce_count) % PORTICO_UI_ANNOUNCE_SLOTS);
    const size_t keep = portico_ui__utf8_prefix(opts->text, strlen(opts->text),
                                                PORTICO_UI_ANNOUNCEMENT_TEXT_MAX - 1u);
    memcpy(ui->announce_text[slot], opts->text, keep);
    ui->announce_text[slot][keep] = '\0';
    /* An out-of-range priority is not a new urgency: it is polite. */
    ui->announce_priority[slot] = opts->priority == PORTICO_UI_ANNOUNCEMENT_ASSERTIVE
                                      ? PORTICO_UI_ANNOUNCEMENT_ASSERTIVE
                                      : PORTICO_UI_ANNOUNCEMENT_POLITE;
    ui->announce_count++;
}

PORTICO_UI_API bool portico_ui_take_announcement(portico_ui *ui,
                                                 const portico_ui_take_announcement_opts *opts) {
    if (!ui || !opts || !opts->out || opts->capacity == 0 || ui->announce_count == 0)
        return false;

    const uint8_t slot = ui->announce_head;
    const char *src = ui->announce_text[slot];
    const size_t n = portico_ui__utf8_prefix(src, strlen(src), opts->capacity - 1u);
    memcpy(opts->out, src, n);
    opts->out[n] = '\0';
    if (opts->out_priority)
        *opts->out_priority = (portico_ui_announcement_priority)ui->announce_priority[slot];

    ui->announce_head = (uint8_t)((ui->announce_head + 1u) % PORTICO_UI_ANNOUNCE_SLOTS);
    ui->announce_count--;
    return true;
}
