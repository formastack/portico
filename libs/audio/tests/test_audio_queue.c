#include "../src/internal.h"
#include "optics_test.h"

static portico_audio_result status = PORTICO_AUDIO_OK;
static unsigned stops;

portico_audio_result audio_backend_start(portico_audio_output *out) {
    (void)out;
    return status;
}

void audio_backend_stop(portico_audio_output *out) {
    (void)out;
    stops++;
}

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#include <time.h>

// Every published frame has a distinct serial, exactly representable in f32.
// Racing clears may skip serials, but may never replay one or tear a frame.
enum : uint32_t { last_serial = 65536 };
static time_t deadline;

static time_t monotonic_seconds(void) {
    struct timespec now = {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec;
}

/* A fast thread can exhaust an iteration budget while its peer is descheduled.
 * Back off on a full or empty ring without changing the required data volume. */
static void idle(unsigned *spins) {
    if (++*spins < 32) {
        sched_yield();
        return;
    }
    *spins = 0;
    nanosleep(&(struct timespec){.tv_nsec = 100000}, nullptr);
}

static void *consume(void *user) {
    portico_audio_output *out = user;
    float previous = 0;
    unsigned spins = 0;
    while (monotonic_seconds() < deadline) {
        float block[11 * 2];
        audio_render(out, block, 11);
        for (unsigned i = 0; i < 22; i += 2) {
            const float left = block[i], right = block[i + 1];
            if (left != -right || (left && left <= previous))
                return out;
            if (left == 1)
                return nullptr;
            if (left)
                previous = left;
        }
        if (!block[0])
            idle(&spins);
        else
            spins = 0;
    }
    return &deadline;
}

static void stress_queue(void) {
    portico_audio_output_desc desc = {48000, 2, 37};
    portico_audio_output *out = nullptr;
    OT_REQUIRE(portico_audio_output_open(&desc, &out) == PORTICO_AUDIO_OK);
    pthread_t consumer;
    deadline = monotonic_seconds() + 10;
    OT_REQUIRE(pthread_create(&consumer, nullptr, consume, out) == 0);
    uint32_t next = 1;
    unsigned spins = 0;
    for (unsigned attempt = 0; next <= last_serial && monotonic_seconds() < deadline; ++attempt) {
        float block[17 * 2];
        const uint32_t left = last_serial - next + 1;
        const uint32_t count = left < 17 ? left : 17;
        for (uint32_t i = 0; i < count; ++i) {
            block[2 * i] = (float)(next + i) / last_serial;
            block[2 * i + 1] = -block[2 * i];
        }
        uint32_t written;
        OT_REQUIRE(portico_audio_output_write(out, block, count, &written) == PORTICO_AUDIO_OK);
        next += written;
        if (!written) {
            idle(&spins);
            continue;
        }
        spins = 0;
        if (next <= last_serial && attempt % 13 == 0)
            OT_REQUIRE(portico_audio_output_clear(out) == PORTICO_AUDIO_OK);
    }
    void *failure = nullptr;
    OT_REQUIRE(pthread_join(consumer, &failure) == 0);
    OT_EXPECT(failure != out);       // No torn or repeated samples.
    OT_EXPECT(failure != &deadline); // Consumer reached the final frame.
    OT_EXPECT(next == last_serial + 1);
    portico_audio_output_close(out);
}
#endif

int main(void) {
    portico_audio_output_desc desc = {.sample_rate = 48000, .channels = 2, .capacity_frames = 3};
    portico_audio_output *out = nullptr;
    status = PORTICO_AUDIO_UNAVAILABLE;
    OT_EXPECT(portico_audio_output_open(&desc, &out) == PORTICO_AUDIO_UNAVAILABLE);
    OT_EXPECT(out == nullptr && !stops);
    status = PORTICO_AUDIO_OK;
    OT_REQUIRE(portico_audio_output_open(&desc, &out) == PORTICO_AUDIO_OK);
    float buffer[10];
    float source[] = {0.1f, -0.1f, 0.2f, -0.2f, 0.3f, -0.3f, 0.4f, -0.4f};
    uint32_t frames;
    OT_EXPECT(portico_audio_output_write(out, nullptr, 0, &frames) == PORTICO_AUDIO_OK && !frames);
    OT_EXPECT(portico_audio_output_write(out, nullptr, 1, &frames) ==
              PORTICO_AUDIO_INVALID_ARGUMENT);
    OT_EXPECT(portico_audio_output_write(out, source, 4, &frames) == PORTICO_AUDIO_OK &&
              frames == 3);
    OT_EXPECT(portico_audio_output_write(out, source, 1, &frames) == PORTICO_AUDIO_OK && !frames);
    OT_EXPECT(portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_OK && frames == 3);
    audio_render(out, buffer, 2);
    OT_EXPECT(!memcmp(buffer, source, 4 * sizeof(float)));
    OT_EXPECT(portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_OK && frames == 1);

    // Read across the physical boundary. Unfilled frames must be silent.
    OT_EXPECT(portico_audio_output_write(out, source, 2, &frames) == PORTICO_AUDIO_OK &&
              frames == 2);
    memset(buffer, 0xff, sizeof buffer);
    audio_render(out, buffer, 5);
    OT_EXPECT(buffer[0] == 0.3f && buffer[1] == -0.3f);
    OT_EXPECT(!memcmp(buffer + 2, source, 4 * sizeof(float)));
    OT_EXPECT(buffer[6] == 0 && buffer[7] == 0 && buffer[8] == 0 && buffer[9] == 0);

    // Clear twice between callbacks. Keep only samples after the last request.
    OT_EXPECT(portico_audio_output_write(out, source, 1, &frames) == PORTICO_AUDIO_OK &&
              frames == 1);
    OT_EXPECT(portico_audio_output_clear(out) == PORTICO_AUDIO_OK);
    OT_EXPECT(portico_audio_output_write(out, source, 1, &frames) == PORTICO_AUDIO_OK &&
              frames == 1);
    OT_EXPECT(portico_audio_output_clear(out) == PORTICO_AUDIO_OK);
    OT_EXPECT(portico_audio_output_write(out, source + 6, 1, &frames) == PORTICO_AUDIO_OK &&
              frames == 1);
    audio_render(out, buffer, 2);
    OT_EXPECT(buffer[0] == 0.4f && buffer[1] == -0.4f && buffer[2] == 0 && buffer[3] == 0);
    OT_EXPECT(portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_OK && !frames);

    // Wrap both cursors repeatedly, including split writes.
    for (int i = 0; i < 24; ++i) {
        OT_REQUIRE(portico_audio_output_write(out, source, 2, &frames) == PORTICO_AUDIO_OK &&
                   frames == 2);
        audio_render(out, buffer, 2);
        OT_EXPECT(!memcmp(buffer, source, 4 * sizeof(float)));
    }
    OT_REQUIRE(portico_audio_output_write(out, source, 2, &frames) == PORTICO_AUDIO_OK &&
               frames == 2);
    // Pause holds queued frames without advancing read, emitting silence.
    bool paused = true;
    OT_EXPECT(portico_audio_output_is_paused(out, &paused) == PORTICO_AUDIO_OK && !paused);
    OT_EXPECT(portico_audio_output_set_paused(out, true) == PORTICO_AUDIO_OK);
    OT_EXPECT(portico_audio_output_is_paused(out, &paused) == PORTICO_AUDIO_OK && paused);
    memset(buffer, 0xff, sizeof buffer);
    audio_render(out, buffer, 2);
    OT_EXPECT(buffer[0] == 0 && buffer[1] == 0 && buffer[2] == 0 && buffer[3] == 0);
    OT_EXPECT(portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_OK && frames == 2);
    OT_EXPECT(portico_audio_output_set_paused(out, false) == PORTICO_AUDIO_OK);
    audio_render(out, buffer, 2);
    OT_EXPECT(!memcmp(buffer, source, 4 * sizeof(float)));
    OT_EXPECT(portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_OK && !frames);

    OT_REQUIRE(portico_audio_output_write(out, source, 2, &frames) == PORTICO_AUDIO_OK &&
               frames == 2);
    audio_disconnect(out);
    audio_render(out, buffer, 2);
    OT_EXPECT(buffer[0] == 0 && buffer[1] == 0 && buffer[2] == 0 && buffer[3] == 0);
    OT_EXPECT(portico_audio_output_write(out, source, 2, &frames) == PORTICO_AUDIO_DISCONNECTED &&
              !frames);
    OT_EXPECT(portico_audio_output_clear(out) == PORTICO_AUDIO_DISCONNECTED);
    OT_EXPECT(portico_audio_output_set_paused(out, true) == PORTICO_AUDIO_DISCONNECTED);
    OT_EXPECT(portico_audio_output_is_paused(out, &paused) == PORTICO_AUDIO_DISCONNECTED);
    OT_EXPECT(portico_audio_output_queued(out, &frames) == PORTICO_AUDIO_DISCONNECTED);
    portico_audio_output_close(out);
    OT_EXPECT(stops == 1);
#ifdef __linux__
    stress_queue();
#endif
    return OT_REPORT();
}
