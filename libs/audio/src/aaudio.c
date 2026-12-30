#include "internal.h"
#include <aaudio/AAudio.h>

static aaudio_data_callback_result_t process(AAudioStream *stream, void *user, void *buffer,
                                             int32_t frames) {
    (void)stream;
    if (frames <= 0)
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    audio_render(user, buffer, (uint32_t)frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

static void stream_error(AAudioStream *stream, void *user, aaudio_result_t error) {
    (void)stream;
    (void)error;
    audio_disconnect(user);
}

void audio_backend_stop(portico_audio_output *out) {
    AAudioStream *stream = out->backend;
    AAudioStream_requestStop(stream);
    AAudioStream_close(stream);
}

portico_audio_result audio_backend_start(portico_audio_output *out) {
    AAudioStreamBuilder *builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
        return PORTICO_AUDIO_UNAVAILABLE;
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setSampleRate(builder, (int32_t)out->desc.sample_rate);
    AAudioStreamBuilder_setChannelCount(builder, (int32_t)out->desc.channels);
    AAudioStreamBuilder_setDataCallback(builder, process, out);
    AAudioStreamBuilder_setErrorCallback(builder, stream_error, out);

    AAudioStream *stream = nullptr;
    const aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK)
        return PORTICO_AUDIO_UNAVAILABLE;
    if (AAudioStream_getFormat(stream) != AAUDIO_FORMAT_PCM_FLOAT ||
        AAudioStream_getSampleRate(stream) != (int32_t)out->desc.sample_rate ||
        AAudioStream_getChannelCount(stream) != (int32_t)out->desc.channels ||
        AAudioStream_requestStart(stream) != AAUDIO_OK) {
        AAudioStream_close(stream);
        return PORTICO_AUDIO_UNAVAILABLE;
    }
    out->backend = stream;
    return PORTICO_AUDIO_OK;
}
