#include "../../version.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

PORTICO_DEFINE_VERSION(portico_audio, PORTICO_AUDIO)

portico_audio_result portico_audio_output_open(const portico_audio_output_desc *desc,
                                               portico_audio_output **out) {
    if (!out)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    *out = nullptr;
    if (!desc || desc->sample_rate < 8000 || desc->sample_rate > 192000 || desc->channels < 1 ||
        desc->channels > 2 || desc->capacity_frames < 1 || desc->capacity_frames > (1u << 20))
        return PORTICO_AUDIO_INVALID_ARGUMENT;

    const size_t count = (size_t)desc->capacity_frames * desc->channels;
    portico_audio_output *stream = malloc(sizeof *stream + count * sizeof(float));
    if (!stream)
        return PORTICO_AUDIO_OUT_OF_MEMORY;
    *stream = (portico_audio_output){.desc = *desc, .discard_until = UINT32_MAX};
    portico_audio_result result = audio_backend_start(stream);
    if (result != PORTICO_AUDIO_OK) {
        free(stream);
        return result;
    }
    *out = stream;
    return PORTICO_AUDIO_OK;
}

void portico_audio_output_close(portico_audio_output *out) {
    if (out) {
        audio_backend_stop(out);
        free(out);
    }
}

static uint32_t distance(const portico_audio_output *out, uint32_t read, uint32_t write) {
    return write >= read ? write - read : write + 2 * out->desc.capacity_frames - read;
}

static uint32_t advance(const portico_audio_output *out, uint32_t pos, uint32_t count) {
    const uint32_t span = 2 * out->desc.capacity_frames;
    return pos + count < span ? pos + count : pos + count - span;
}

portico_audio_result portico_audio_output_queued(const portico_audio_output *out,
                                                 uint32_t *frames) {
    if (!frames)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    *frames = 0;
    if (!out)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    if (atomic_load_explicit(&out->disconnected, memory_order_acquire))
        return PORTICO_AUDIO_DISCONNECTED;
    *frames = distance(out, atomic_load_explicit(&out->read, memory_order_acquire),
                       atomic_load_explicit(&out->write, memory_order_relaxed));
    return PORTICO_AUDIO_OK;
}

portico_audio_result portico_audio_output_clear(portico_audio_output *out) {
    if (!out)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    if (atomic_load_explicit(&out->disconnected, memory_order_acquire))
        return PORTICO_AUDIO_DISCONNECTED;
    atomic_store_explicit(&out->discard_until,
                          atomic_load_explicit(&out->write, memory_order_relaxed),
                          memory_order_release);
    return PORTICO_AUDIO_OK;
}

portico_audio_result portico_audio_output_set_paused(portico_audio_output *out, bool paused) {
    if (!out)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    if (atomic_load_explicit(&out->disconnected, memory_order_acquire))
        return PORTICO_AUDIO_DISCONNECTED;
    atomic_store_explicit(&out->paused, paused ? 1u : 0u, memory_order_release);
    return PORTICO_AUDIO_OK;
}

portico_audio_result portico_audio_output_is_paused(const portico_audio_output *out, bool *paused) {
    if (!paused)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    *paused = false;
    if (!out)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    if (atomic_load_explicit(&out->disconnected, memory_order_acquire))
        return PORTICO_AUDIO_DISCONNECTED;
    *paused = atomic_load_explicit(&out->paused, memory_order_acquire) != 0u;
    return PORTICO_AUDIO_OK;
}

portico_audio_result portico_audio_output_write(portico_audio_output *out, const float *samples,
                                                uint32_t frames, uint32_t *written) {
    if (!written)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    *written = 0;
    if (!samples && frames)
        return PORTICO_AUDIO_INVALID_ARGUMENT;
    uint32_t queued;
    const portico_audio_result status = portico_audio_output_queued(out, &queued);
    if (status != PORTICO_AUDIO_OK)
        return status;
    const uint32_t capacity = out->desc.capacity_frames;
    if (frames > capacity - queued)
        frames = capacity - queued;
    if (!frames)
        return PORTICO_AUDIO_OK;
    const uint32_t write = atomic_load_explicit(&out->write, memory_order_relaxed);
    const uint32_t start = write % capacity;
    const uint32_t first = frames < capacity - start ? frames : capacity - start;
    const uint32_t channels = out->desc.channels;
    memcpy(out->samples + start * channels, samples, first * channels * sizeof(float));
    if (first < frames)
        memcpy(out->samples, samples + first * channels,
               (frames - first) * channels * sizeof(float));
    atomic_store_explicit(&out->write, advance(out, write, frames), memory_order_release);
    *written = frames;
    return PORTICO_AUDIO_OK;
}

void audio_render(portico_audio_output *out, float *buffer, uint32_t frames) {
    const uint32_t channels = out->desc.channels;
    // A backend can deliver another callback after reporting device loss.
    // Do not replay stale sound on a replacement route before close.
    if (atomic_load_explicit(&out->disconnected, memory_order_acquire)) {
        memset(buffer, 0, (size_t)frames * channels * sizeof(float));
        return;
    }
    if (atomic_load_explicit(&out->paused, memory_order_acquire)) {
        memset(buffer, 0, (size_t)frames * channels * sizeof(float));
        return;
    }
    uint32_t read = atomic_load_explicit(&out->read, memory_order_relaxed);
    // Snapshot the tail before taking a clear request. A clear racing this
    // block therefore cannot rewind the next block over samples just played.
    uint32_t write = atomic_load_explicit(&out->write, memory_order_acquire);
    const uint32_t discard =
        atomic_exchange_explicit(&out->discard_until, UINT32_MAX, memory_order_acquire);
    if (discard != UINT32_MAX) {
        if (distance(out, read, discard) > distance(out, read, write))
            write = discard;
        read = discard;
    }
    const uint32_t avail = distance(out, read, write);
    const uint32_t count = frames < avail ? frames : avail;
    const uint32_t capacity = out->desc.capacity_frames;
    const uint32_t start = read % capacity;
    const uint32_t first = count < capacity - start ? count : capacity - start;
    memcpy(buffer, out->samples + start * channels, first * channels * sizeof(float));
    if (first < count)
        memcpy(buffer + first * channels, out->samples, (count - first) * channels * sizeof(float));
    atomic_store_explicit(&out->read, advance(out, read, count), memory_order_release);
    if (count < frames)
        memset(buffer + count * channels, 0, (size_t)(frames - count) * channels * sizeof(float));
}
