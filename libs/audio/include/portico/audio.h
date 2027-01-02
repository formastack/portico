/* Portico audio output. No window, UI context or graphics device is required. */
#ifndef PORTICO_AUDIO_H
#define PORTICO_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && !defined(PORTICO_AUDIO_STATIC)
#ifdef PORTICO_AUDIO_BUILDING
#define PORTICO_AUDIO_API __declspec(dllexport)
#else
#define PORTICO_AUDIO_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define PORTICO_AUDIO_API __attribute__((visibility("default")))
#else
#define PORTICO_AUDIO_API
#endif

#define PORTICO_AUDIO_VERSION_MAJOR 0
#define PORTICO_AUDIO_VERSION_MINOR 0
#define PORTICO_AUDIO_VERSION_PATCH 10
#define PORTICO_AUDIO_VERSION_NUMBER                                                               \
    (((uint32_t)PORTICO_AUDIO_VERSION_MAJOR << 16) |                                               \
     ((uint32_t)PORTICO_AUDIO_VERSION_MINOR << 8) | (uint32_t)PORTICO_AUDIO_VERSION_PATCH)

PORTICO_AUDIO_API void portico_audio_version(int *major, int *minor, int *patch);
PORTICO_AUDIO_API uint32_t portico_audio_version_number(void);
/* Return true only for an exact match with the loaded library version. */
PORTICO_AUDIO_API bool portico_audio_version_check(int major, int minor, int patch);
PORTICO_AUDIO_API const char *portico_audio_version_string(void);

typedef struct portico_audio_output portico_audio_output;

typedef enum portico_audio_result : uint32_t {
    PORTICO_AUDIO_OK,
    PORTICO_AUDIO_INVALID_ARGUMENT,
    PORTICO_AUDIO_OUT_OF_MEMORY,
    PORTICO_AUDIO_UNAVAILABLE,
    PORTICO_AUDIO_DISCONNECTED,
} portico_audio_result;

typedef struct portico_audio_output_desc {
    uint32_t sample_rate;     /* frames per second, 8000 to 192000 */
    uint32_t channels;        /* 1 for mono, 2 for interleaved left and right */
    uint32_t capacity_frames; /* application queue size, 1 to 1048576 */
} portico_audio_output_desc;

/* Open the default output and start consuming PCM. May block during device
 * negotiation. The descriptor is copied. On failure *out is set to nullptr.
 * A stream has a single owner. Serialize all operations including close.
 * After DISCONNECTED, close the stream and reopen when appropriate. */
[[nodiscard]] PORTICO_AUDIO_API portico_audio_result
portico_audio_output_open(const portico_audio_output_desc *desc, portico_audio_output **out);

/* Copy complete frames into the queue until full or the input is exhausted.
 * Supply frames * channels normalized floats in [-1,1].
 * On success *written is the accepted frame count, possibly zero if full.
 * On failure *written is zero. Retry the remainder on a later update.
 * This operation does not block or allocate. Underruns produce silence. */
[[nodiscard]] PORTICO_AUDIO_API portico_audio_result portico_audio_output_write(
    portico_audio_output *output, const float *samples, uint32_t frames, uint32_t *written);

/* Return frames still in the application queue. Excludes native device
 * buffering, so zero does not mean that a speaker has played the last sample. */
[[nodiscard]] PORTICO_AUDIO_API portico_audio_result
portico_audio_output_queued(const portico_audio_output *output, uint32_t *frames);

/* Discard queued frames at the next device callback. Samples already in
 * flight are unaffected. New writes after the clear are retained. */
[[nodiscard]] PORTICO_AUDIO_API portico_audio_result
portico_audio_output_clear(portico_audio_output *output);

/* Pause or resume playback without closing the device stream. While paused
 * the audio callback outputs silence without advancing the ring queue. */
[[nodiscard]] PORTICO_AUDIO_API portico_audio_result
portico_audio_output_set_paused(portico_audio_output *output, bool paused);

/* Query whether the stream is currently paused. */
[[nodiscard]] PORTICO_AUDIO_API portico_audio_result
portico_audio_output_is_paused(const portico_audio_output *output, bool *paused);

/* Stop and join device callbacks, discard any pending audio, free the stream.
 * Passing nullptr is harmless. Do not use the stream after this call. */
PORTICO_AUDIO_API void portico_audio_output_close(portico_audio_output *output);

#ifdef __cplusplus
}
#endif
#endif
