/* Run the actual worker and queue with a scripted endpoint. Only the device
 * factory is replaced, so this test also runs without an audio device. */
#define WIN32_LEAN_AND_MEAN
#include "../src/internal.h"
#include "optics_test.h"
#include <windows.h>

#include <audioclient.h>

typedef enum failure : uint32_t {
    NONE,
    NO_ENDPOINT,
    PRIME_ACQUIRE,
    PRIME_SUBMIT,
    START_FAILED,
    INVALID_PADDING,
    PLAYBACK_SUBMIT,
} failure;

static struct {
    failure fault;
    UINT32 capacity;
    HANDLE wake;
    DWORD thread;
    unsigned acquired, submitted, padding_queries, starts, stops;
    unsigned clients_released, renderers_released;
    float pcm[512 * 2];
} device;

static HRESULT STDMETHODCALLTYPE initialize(IAudioClient *self, AUDCLNT_SHAREMODE mode, DWORD flags,
                                            REFERENCE_TIME duration, REFERENCE_TIME periodicity,
                                            const WAVEFORMATEX *format, LPCGUID session) {
    OT_EXPECT(mode == AUDCLNT_SHAREMODE_SHARED && (flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK));
    OT_EXPECT(format->nSamplesPerSec == 44100 && format->nChannels == 2);
    OT_EXPECT(format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT && format->nBlockAlign == 8);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE set_event(IAudioClient *self, HANDLE wake) {
    device.wake = wake;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_capacity(IAudioClient *self, UINT32 *frames) {
    *frames = device.capacity;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_period(IAudioClient *self, REFERENCE_TIME *period,
                                            REFERENCE_TIME *minimum) {
    *period = 50000; /* 5 ms at 44.1 kHz needs 221 frames. */
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE get_padding(IAudioClient *self, UINT32 *padding) {
    ++device.padding_queries;
    *padding = device.fault == INVALID_PADDING ? device.capacity + 1 : device.capacity - 3;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE acquire(IAudioRenderClient *self, UINT32 frames, BYTE **data) {
    ++device.acquired;
    OT_REQUIRE(frames > 0 && frames <= device.capacity);
    if (device.fault == PRIME_ACQUIRE)
        return AUDCLNT_E_DEVICE_INVALIDATED;
    for (UINT32 i = 0; i < frames * 2; ++i)
        device.pcm[i] = 1;
    *data = (BYTE *)device.pcm;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE submit(IAudioRenderClient *self, UINT32 frames, DWORD flags) {
    ++device.submitted;
    OT_EXPECT(device.acquired == device.submitted);
    if (!device.starts) {
        OT_EXPECT(flags == AUDCLNT_BUFFERFLAGS_SILENT);
        OT_EXPECT(frames == (device.capacity < 221 ? device.capacity : 221));
        return device.fault == PRIME_SUBMIT ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK;
    }
    OT_EXPECT(!flags && frames == 3);
    return device.fault == PLAYBACK_SUBMIT ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK;
}

static ULONG STDMETHODCALLTYPE release_renderer(IAudioRenderClient *self) {
    OT_EXPECT(GetCurrentThreadId() == device.thread);
    ++device.renderers_released;
    return 0;
}

static HRESULT STDMETHODCALLTYPE service(IAudioClient *self, REFIID iid, void **out) {
    static IAudioRenderClientVtbl table = {
        .Release = release_renderer, .GetBuffer = acquire, .ReleaseBuffer = submit};
    static IAudioRenderClient renderer = {.lpVtbl = &table};
    OT_EXPECT(IsEqualIID(iid, &IID_IAudioRenderClient));
    *out = &renderer;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE start(IAudioClient *self) {
    ++device.starts;
    OT_EXPECT(device.submitted == 1);
    return device.fault == START_FAILED ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK;
}

static HRESULT STDMETHODCALLTYPE stop(IAudioClient *self) {
    ++device.stops;
    return S_OK;
}

static ULONG STDMETHODCALLTYPE release_client(IAudioClient *self) {
    OT_EXPECT(GetCurrentThreadId() == device.thread && device.renderers_released == 1);
    ++device.clients_released;
    return 0;
}

IAudioClient *audio_wasapi_default_client(void) {
    static IAudioClientVtbl table = {.Initialize = initialize,
                                     .SetEventHandle = set_event,
                                     .GetBufferSize = get_capacity,
                                     .GetDevicePeriod = get_period,
                                     .GetService = service,
                                     .GetCurrentPadding = get_padding,
                                     .Start = start,
                                     .Stop = stop,
                                     .Release = release_client};
    static IAudioClient client = {.lpVtbl = &table};
    device.thread = GetCurrentThreadId();
    return device.fault == NO_ENDPOINT ? nullptr : &client;
}

static void exercise(failure fault, UINT32 capacity) {
    device = (typeof(device)){.fault = fault, .capacity = capacity};
    const portico_audio_output_desc desc = {44100, 2, 8};
    portico_audio_output *out = nullptr;
    const portico_audio_result opened = portico_audio_output_open(&desc, &out);
    OT_EXPECT(device.thread && device.thread != GetCurrentThreadId());
    if (fault == NONE || fault == INVALID_PADDING || fault == PLAYBACK_SUBMIT) {
        OT_REQUIRE(opened == PORTICO_AUDIO_OK && out);
        if (fault != NONE) {
            uint32_t frames;
            const float pcm[] = {0.25f, -0.25f, 0.5f, -0.5f};
            OT_REQUIRE(portico_audio_output_write(out, pcm, 2, &frames) == PORTICO_AUDIO_OK);
            OT_EXPECT(frames == 2);
            OT_REQUIRE(SetEvent(device.wake));
            const ULONGLONG deadline = GetTickCount64() + 3000;
            while (portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_OK &&
                   GetTickCount64() < deadline)
                Sleep(1);
            OT_EXPECT(portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_DISCONNECTED);
            OT_EXPECT(frames == 0);
            OT_EXPECT(portico_audio_output_write(out, pcm, 2, &frames) ==
                      PORTICO_AUDIO_DISCONNECTED);
            OT_EXPECT(frames == 0);
        }
        portico_audio_output_close(out);
        OT_EXPECT(device.starts == 1 && device.stops == 1);
        OT_EXPECT(device.padding_queries == (fault != NONE));
        if (fault == PLAYBACK_SUBMIT) {
            const float expected[] = {0.25f, -0.25f, 0.5f, -0.5f, 0, 0};
            OT_EXPECT_MEM_EQ(device.pcm, expected, sizeof expected);
            OT_EXPECT(device.submitted == 2);
        } else {
            OT_EXPECT(device.acquired == 1 && device.submitted == 1);
        }
    } else {
        OT_REQUIRE(opened == PORTICO_AUDIO_UNAVAILABLE && !out);
        OT_EXPECT(device.starts == (fault == START_FAILED) && !device.stops);
        OT_EXPECT(device.acquired == (fault != NO_ENDPOINT));
        OT_EXPECT(device.submitted == (fault == START_FAILED || fault == PRIME_SUBMIT));
    }
    OT_EXPECT(device.clients_released == (fault != NO_ENDPOINT));
    OT_EXPECT(device.renderers_released == (fault != NO_ENDPOINT));
}

int main(void) {
    exercise(NO_ENDPOINT, 512);
    exercise(PRIME_ACQUIRE, 512);
    exercise(PRIME_SUBMIT, 512);
    exercise(START_FAILED, 512);
    exercise(INVALID_PADDING, 512);
    exercise(PLAYBACK_SUBMIT, 512);
    exercise(NONE, 4);
    return OT_REPORT();
}
