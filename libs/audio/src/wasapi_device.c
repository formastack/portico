#include "internal.h"
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// The worker defines the audio interface IDs. Define only the endpoint IDs here.
// clang-format off
#include <audioclient.h>
#include <initguid.h>
#include <mmdeviceapi.h>
// clang-format on

IAudioClient *audio_wasapi_default_client(void) {
    IMMDeviceEnumerator *enumerator = nullptr;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                &IID_IMMDeviceEnumerator, (void **)&enumerator)))
        return nullptr;
    IMMDevice *endpoint = nullptr;
    const HRESULT result =
        IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eMultimedia, &endpoint);
    IMMDeviceEnumerator_Release(enumerator);
    if (FAILED(result))
        return nullptr;
    IAudioClient *client = nullptr;
    const HRESULT activated =
        IMMDevice_Activate(endpoint, &IID_IAudioClient, CLSCTX_ALL, nullptr, (void **)&client);
    IMMDevice_Release(endpoint);
    return SUCCEEDED(activated) ? client : nullptr;
}
