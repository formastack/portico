/* A shell process can exercise AAudio without an Activity, audio focus or
 * microphone access. Only zeros are submitted to the shared output. */
#include "optics_test.h"
#include <portico/audio.h>
#include <time.h>

int main(void) {
    const float silence[512] = {};
    for (uint32_t channels = 1; channels <= 2; ++channels) {
        const portico_audio_output_desc desc = {
            .sample_rate = 48000, .channels = channels, .capacity_frames = 256};
        portico_audio_output *output = nullptr;
        OT_REQUIRE(portico_audio_output_open(&desc, &output) == PORTICO_AUDIO_OK);
        uint32_t frames = 0;
        OT_REQUIRE(portico_audio_output_write(output, silence, 256, &frames) == PORTICO_AUDIO_OK);
        OT_EXPECT(frames == 256);
        /* The device callback must drain real queued data before clear/close. */
        for (int poll = 0; frames && poll < 300; ++poll) {
            nanosleep(&(struct timespec){.tv_nsec = 10000000}, nullptr);
            OT_REQUIRE(portico_audio_output_queued(output, &frames) == PORTICO_AUDIO_OK);
        }
        OT_EXPECT(frames == 0);
        OT_EXPECT(portico_audio_output_clear(output) == PORTICO_AUDIO_OK);
        portico_audio_output_close(output);
    }
    return OT_REPORT();
}
