#include "internal.h"
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdlib.h>

struct backend {
    struct pw_thread_loop *loop;
    struct pw_stream *stream;
    portico_audio_output *out;
};

static void state_changed(void *userdata, enum pw_stream_state old, enum pw_stream_state state,
                          const char *error) {
    (void)error;
    struct backend *b = userdata;
    // PAUSED is normal during negotiation. Once running, Portico never
    // pauses a stream. Loss of the active route can leave the server alive
    // and the stream permanently PAUSED, without an ERROR or UNCONNECTED.
    if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED ||
        (old == PW_STREAM_STATE_STREAMING && state == PW_STREAM_STATE_PAUSED))
        audio_disconnect(b->out);
    pw_thread_loop_signal(b->loop, false);
}

static void process(void *userdata) {
    struct backend *b = userdata;
    struct pw_buffer *buffer = pw_stream_dequeue_buffer(b->stream);
    if (!buffer)
        return;
    struct spa_data *data = buffer->buffer->datas;
    if (!buffer->buffer->n_datas || !data->data || !data->chunk) {
        audio_disconnect(b->out);
        pw_stream_queue_buffer(b->stream, buffer);
        return;
    }
    const uint32_t stride = b->out->desc.channels * sizeof(float);
    uint32_t frames = data->maxsize / stride;
    if (buffer->requested && buffer->requested < frames)
        frames = (uint32_t)buffer->requested;
    audio_render(b->out, data->data, frames);
    data->chunk->offset = 0;
    data->chunk->stride = (int32_t)stride;
    data->chunk->size = frames * stride;
    buffer->size = frames;
    if (pw_stream_queue_buffer(b->stream, buffer) < 0)
        audio_disconnect(b->out);
}

static const struct pw_stream_events events = {
    .version = PW_VERSION_STREAM_EVENTS,
    .state_changed = state_changed,
    .process = process,
};

static void destroy(struct backend *b) {
    if (b->stream)
        pw_stream_destroy(b->stream);
    if (b->loop)
        pw_thread_loop_destroy(b->loop);
    free(b);
    pw_deinit();
}

void audio_backend_stop(portico_audio_output *out) {
    struct backend *b = out->backend;
    pw_thread_loop_stop(b->loop);
    destroy(b);
}

portico_audio_result audio_backend_start(portico_audio_output *out) {
    struct backend *b = calloc(1, sizeof *b);
    if (!b)
        return PORTICO_AUDIO_OUT_OF_MEMORY;
    b->out = out;
    pw_init(nullptr, nullptr);
    b->loop = pw_thread_loop_new("portico-audio", nullptr);
    if (!b->loop)
        goto fail;
    struct pw_properties *props =
        pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", nullptr);
    if (!props)
        goto fail;
    b->stream =
        pw_stream_new_simple(pw_thread_loop_get_loop(b->loop), "Portico", props, &events, b);
    if (!b->stream)
        goto fail;

    uint8_t storage[512];
    struct spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage, sizeof storage);
    struct spa_audio_info_raw format = {
        .format = SPA_AUDIO_FORMAT_F32,
        .rate = out->desc.sample_rate,
        .channels = out->desc.channels,
        .position = {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR},
    };
    if (format.channels == 1)
        format.position[0] = SPA_AUDIO_CHANNEL_MONO;
    const struct spa_pod *param =
        spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &format);
    // The application decides when to reopen on the new default endpoint.
    if (!param || pw_stream_connect(b->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                                    PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS |
                                        PW_STREAM_FLAG_RT_PROCESS | PW_STREAM_FLAG_DONT_RECONNECT,
                                    &param, 1) < 0)
        goto fail;
    if (pw_thread_loop_start(b->loop) < 0)
        goto fail;
    // Negotiation can stall indefinitely on a server with no playback sink.
    // Only publish an output that has actually reached STREAMING.
    pw_thread_loop_lock(b->loop);
    struct timespec deadline;
    int rc = pw_thread_loop_get_time(b->loop, &deadline, 1500000000LL);
    while (rc >= 0 && !atomic_load(&out->disconnected) &&
           pw_stream_get_state(b->stream, nullptr) != PW_STREAM_STATE_STREAMING)
        rc = pw_thread_loop_timed_wait_full(b->loop, &deadline);
    pw_thread_loop_unlock(b->loop);
    if (rc < 0 || atomic_load(&out->disconnected)) {
        pw_thread_loop_stop(b->loop);
        goto fail;
    }
    out->backend = b;
    return PORTICO_AUDIO_OK;
fail:
    destroy(b);
    return PORTICO_AUDIO_UNAVAILABLE;
}
