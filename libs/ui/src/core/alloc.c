/* UI context storage. A snapshot retains its device independently. */
#include "../internal.h"
#include "context_alloc.h"

void *portico_ui__alloc(portico_ui *ui, size_t bytes) {
    return portico_ui__context_alloc(ui->device, bytes, "host");
}

void portico_ui__free(portico_ui *ui, void *ptr) {
    portico_ui__context_free(ui->device, ptr, "host");
}

static void *arena_alloc(size_t bytes, void *device) {
    return portico_ui__context_alloc(device, bytes, "arena");
}

static void arena_free(void *ptr, void *device) {
    portico_ui__context_free(device, ptr, "arena");
}

optics_gfx_result portico_ui__arena_init(portico_ui *ui, optics_gfx_arena *arena, size_t bytes) {
    const optics_gfx_allocator alloc = {
        .alloc = arena_alloc, .free = arena_free, .user = ui->device};
    return optics_gfx_arena_init(arena, bytes, &alloc);
}

void *portico_ui__alloc_by_device(optics_gfx_device *d, size_t bytes) {
    return portico_ui__context_alloc(d, bytes, "snapshot");
}

void portico_ui__free_by_device(optics_gfx_device *d, void *ptr) {
    portico_ui__context_free(d, ptr, "snapshot");
}
