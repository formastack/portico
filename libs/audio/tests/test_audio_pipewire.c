/* Run only through pipewire.py against an isolated server. */
#include "optics_test.h"
#include <portico/audio.h>
#include <time.h>

static portico_audio_output *play(uint32_t rate, uint32_t channels) {
    portico_audio_output_desc desc = {rate, channels, 1901};
    portico_audio_output *out = nullptr;
    OT_REQUIRE(portico_audio_output_open(&desc, &out) == PORTICO_AUDIO_OK);
    float samples[2048 * 2] = {};
    uint32_t count;
    OT_REQUIRE(portico_audio_output_write(out, samples, 2048, &count) == PORTICO_AUDIO_OK);
    OT_EXPECT(count == desc.capacity_frames);
    for (unsigned i = 0; i < 400 && count; i++) {
        nanosleep(&(struct timespec){.tv_nsec = 5000000}, nullptr);
        OT_REQUIRE(portico_audio_output_queued(out, &count) == PORTICO_AUDIO_OK);
    }
    OT_EXPECT(count == 0);
    return out;
}

int main(void) {
    OT_REQUIRE(getenv("PORTICO_TEST_PIPEWIRE"));
    portico_audio_output *mono = play(44100, 1);
    portico_audio_output *stereo = play(48000, 2);
    portico_audio_output_close(mono);
    // The harness now removes the private playback sink or its server.
    puts("drained");
    fflush(stdout);
    uint32_t frames;
    portico_audio_result status = PORTICO_AUDIO_OK;
    for (unsigned i = 0; i < 400 && status == PORTICO_AUDIO_OK; i++) {
        nanosleep(&(struct timespec){.tv_nsec = 5000000}, nullptr);
        status = portico_audio_output_queued(stereo, &frames);
    }
    OT_EXPECT(status == PORTICO_AUDIO_DISCONNECTED);
    const float frame[] = {0.25f, -0.25f};
    OT_EXPECT(portico_audio_output_write(stereo, frame, 1, &frames) == PORTICO_AUDIO_DISCONNECTED);
    OT_EXPECT(frames == 0);
    OT_EXPECT(portico_audio_output_clear(stereo) == PORTICO_AUDIO_DISCONNECTED);
    portico_audio_output_close(stereo);

    portico_audio_output_desc desc = {48000, 2, 4096};
    OT_EXPECT(portico_audio_output_open(&desc, &stereo) == PORTICO_AUDIO_UNAVAILABLE);
    OT_EXPECT(!stereo);
    return OT_REPORT();
}
