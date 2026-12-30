/* Exercise the real WASAPI worker without emitting audible samples. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include "optics_test.h"
#include <portico/audio.h>
#include <windows.h>

// clang-format off
#include <initguid.h>
#include <mmdeviceapi.h>
// clang-format on

static bool default_output_available(void) {
    IMMDeviceEnumerator *enumerator = nullptr;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                &IID_IMMDeviceEnumerator, (void **)&enumerator)))
        return false;
    IMMDevice *endpoint = nullptr;
    const HRESULT result =
        IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eMultimedia, &endpoint);
    if (endpoint)
        IMMDevice_Release(endpoint);
    IMMDeviceEnumerator_Release(enumerator);
    return SUCCEEDED(result);
}

int main(void) {
    OT_REQUIRE(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    const bool available = default_output_available();
    const portico_audio_output_desc desc = {
        .sample_rate = 48000, .channels = 2, .capacity_frames = 256};
    for (int i = 0; i < 2; ++i) {
        portico_audio_output *output = nullptr;
        const portico_audio_result result = portico_audio_output_open(&desc, &output);
        if (!available) {
            OT_EXPECT(result == PORTICO_AUDIO_UNAVAILABLE && !output);
        } else {
            OT_REQUIRE(result == PORTICO_AUDIO_OK && output);
            const float silence[512] = {};
            uint32_t count = 0;
            OT_REQUIRE(portico_audio_output_write(output, silence, 256, &count) ==
                       PORTICO_AUDIO_OK);
            OT_EXPECT(count == 256);
            const ULONGLONG deadline = GetTickCount64() + 3000;
            do {
                Sleep(5);
                OT_REQUIRE(portico_audio_output_queued(output, &count) == PORTICO_AUDIO_OK);
            } while (count && GetTickCount64() < deadline);
            OT_EXPECT(count == 0);
        }
        portico_audio_output_close(output);
    }
    CoUninitialize();
    OT_SKIP_IF(!available, "WASAPI failure path checked, no default endpoint for playback");
    return OT_REPORT();
}
