#include "optics_test.h"
#include <portico/audio.h>

int main(void) {
    OT_EXPECT(portico_audio_version_number() == PORTICO_AUDIO_VERSION_NUMBER);
    OT_EXPECT(portico_audio_version_check(PORTICO_AUDIO_VERSION_MAJOR, PORTICO_AUDIO_VERSION_MINOR,
                                          PORTICO_AUDIO_VERSION_PATCH));
    portico_audio_output *out = nullptr;
    OT_EXPECT(portico_audio_output_open(nullptr, &out) == PORTICO_AUDIO_INVALID_ARGUMENT);
    portico_audio_output_desc desc = {.sample_rate = 48000, .channels = 2, .capacity_frames = 1024};
    OT_EXPECT(portico_audio_output_open(&desc, nullptr) == PORTICO_AUDIO_INVALID_ARGUMENT);
    desc.channels = 3;
    OT_EXPECT(portico_audio_output_open(&desc, &out) == PORTICO_AUDIO_INVALID_ARGUMENT);
    desc.channels = 2;
    desc.capacity_frames = UINT32_MAX;
    OT_EXPECT(portico_audio_output_open(&desc, &out) == PORTICO_AUDIO_INVALID_ARGUMENT);
    desc.capacity_frames = 64;
    desc.sample_rate = 0;
    OT_EXPECT(portico_audio_output_open(&desc, &out) == PORTICO_AUDIO_INVALID_ARGUMENT);
    OT_EXPECT(!out);
    uint32_t count = 1;
    OT_EXPECT(portico_audio_output_queued(nullptr, &count) == PORTICO_AUDIO_INVALID_ARGUMENT);
    OT_EXPECT(count == 0);
    OT_EXPECT(portico_audio_output_write(nullptr, nullptr, 1, &count) ==
              PORTICO_AUDIO_INVALID_ARGUMENT);
    OT_EXPECT(portico_audio_output_clear(nullptr) == PORTICO_AUDIO_INVALID_ARGUMENT);
    portico_audio_output_close(nullptr);
    return OT_REPORT();
}
