/* Keep the COM apartment, endpoint and rendering calls on a single worker.
 * Applications may use either apartment model, including a Win32 STA UI. */
#include "internal.h"
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <stdlib.h>
#include <windows.h>

// Instantiate the audio interface IDs in this translation unit.
#include <initguid.h>

#include <audioclient.h>

struct backend {
    HANDLE ready;
    HANDLE stop;
    HANDLE thread;
    portico_audio_output *out;
};

/* Confirm the endpoint accepts a packet before publishing a live stream.
 * Prime only one engine period, even when the endpoint holds several. */
static bool prime(IAudioClient *client, IAudioRenderClient *renderer, UINT32 capacity,
                  uint32_t rate) {
    REFERENCE_TIME period = 0;
    if (FAILED(IAudioClient_GetDevicePeriod(client, &period, nullptr)) || period <= 0)
        return false;
    constexpr uint64_t ticks_per_second = 10000000;
    UINT32 frames = capacity;
    if ((uint64_t)period < (uint64_t)capacity * ticks_per_second / rate)
        frames = (UINT32)(((uint64_t)period * rate + ticks_per_second - 1) / ticks_per_second);
    BYTE *data = nullptr;
    return SUCCEEDED(IAudioRenderClient_GetBuffer(renderer, frames, &data)) &&
           SUCCEEDED(
               IAudioRenderClient_ReleaseBuffer(renderer, frames, AUDCLNT_BUFFERFLAGS_SILENT));
}

static DWORD WINAPI render_thread(void *userdata) {
    struct backend *b = userdata;
    portico_audio_output *out = b->out;
    const WORD channels = (WORD)out->desc.channels;
    WAVEFORMATEX format = {
        .wFormatTag = WAVE_FORMAT_IEEE_FLOAT,
        .nChannels = channels,
        .nSamplesPerSec = out->desc.sample_rate,
        .nAvgBytesPerSec = out->desc.sample_rate * channels * sizeof(float),
        .nBlockAlign = (WORD)(channels * sizeof(float)),
        .wBitsPerSample = 32,
    };
    const DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                        AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY | AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
    const bool initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    IAudioClient *client = initialized ? audio_wasapi_default_client() : nullptr;
    IAudioRenderClient *renderer = nullptr;
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    UINT32 capacity = 0;
    if (!client || !wake ||
        FAILED(IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format,
                                       nullptr)) ||
        FAILED(IAudioClient_SetEventHandle(client, wake)) ||
        FAILED(IAudioClient_GetBufferSize(client, &capacity)) || !capacity ||
        FAILED(IAudioClient_GetService(client, &IID_IAudioRenderClient, (void **)&renderer)) ||
        !prime(client, renderer, capacity, format.nSamplesPerSec) ||
        FAILED(IAudioClient_Start(client)))
        goto done;
    SetEvent(b->ready);

    const HANDLE events[] = {b->stop, wake};
    while (WaitForMultipleObjects(2, events, FALSE, 2000) == WAIT_OBJECT_0 + 1) {
        UINT32 padded;
        if (FAILED(IAudioClient_GetCurrentPadding(client, &padded)) || padded > capacity)
            break;
        const UINT32 frames = capacity - padded;
        if (!frames)
            continue;
        BYTE *data = nullptr;
        if (FAILED(IAudioRenderClient_GetBuffer(renderer, frames, &data)))
            break;
        audio_render(out, (float *)data, frames);
        if (FAILED(IAudioRenderClient_ReleaseBuffer(renderer, frames, 0)))
            break;
    }
    IAudioClient_Stop(client);
done:
    audio_disconnect(out);
    if (renderer)
        IAudioRenderClient_Release(renderer);
    if (client)
        IAudioClient_Release(client);
    if (wake)
        CloseHandle(wake);
    if (initialized)
        CoUninitialize();
    return 0;
}

static void destroy(struct backend *b) {
    if (b->thread) {
        SetEvent(b->stop);
        WaitForSingleObject(b->thread, INFINITE);
        CloseHandle(b->thread);
    }
    if (b->stop)
        CloseHandle(b->stop);
    if (b->ready)
        CloseHandle(b->ready);
    free(b);
}

void audio_backend_stop(portico_audio_output *out) {
    destroy(out->backend);
}

portico_audio_result audio_backend_start(portico_audio_output *out) {
    struct backend *b = calloc(1, sizeof *b);
    if (!b)
        return PORTICO_AUDIO_OUT_OF_MEMORY;
    b->out = out;
    b->ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    b->stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (b->ready && b->stop)
        b->thread = CreateThread(nullptr, 0, render_thread, b, 0, nullptr);
    const HANDLE events[] = {b->ready, b->thread};
    if (!b->thread || WaitForMultipleObjects(2, events, FALSE, 5000) != WAIT_OBJECT_0) {
        destroy(b);
        return PORTICO_AUDIO_UNAVAILABLE;
    }
    out->backend = b;
    return PORTICO_AUDIO_OK;
}
