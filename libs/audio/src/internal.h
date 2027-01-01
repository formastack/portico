#ifndef PORTICO_AUDIO_INTERNAL_H
#define PORTICO_AUDIO_INTERNAL_H

#include <portico/audio.h>
#include <stdatomic.h>

/* Exactly one application producer and one device consumer. Cursors wrap
 * at twice the capacity so an empty ring is distinct from a full one even
 * for non-power-of-two capacities. Only the consumer moves read. */
struct portico_audio_output {
    portico_audio_output_desc desc;
    void *backend;
    atomic_uint read;
    atomic_uint write;
    atomic_uint discard_until;
    atomic_uint paused;
    atomic_uint disconnected;
    float samples[];
};

static_assert(ATOMIC_INT_LOCK_FREE == 2, "Audio callbacks require lock-free atomics");
static_assert(sizeof(unsigned int) == sizeof(uint32_t), "32-bit audio queue indices");

portico_audio_result audio_backend_start(portico_audio_output *out);
void audio_backend_stop(portico_audio_output *out);
void audio_render(portico_audio_output *out, float *buffer, uint32_t frames);

#ifdef _WIN32
struct IAudioClient;
[[nodiscard]] struct IAudioClient *audio_wasapi_default_client(void);
#endif

static inline void audio_disconnect(portico_audio_output *out) {
    atomic_store_explicit(&out->disconnected, 1, memory_order_release);
}

#endif
