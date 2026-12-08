#include <climits>
#include <cstdio>
#include "common/time_utils.hpp"
#include "test_utils.hpp"

static void test_first_frame_wait_floor() {
    VERIFY(time_utils::first_frame_wait_ms(0) == 5000);
    VERIFY(time_utils::first_frame_wait_ms(30) == 5000);
    VERIFY(time_utils::first_frame_wait_ms(50) == 5000);
    VERIFY(time_utils::first_frame_wait_ms(51) == 5100);
    VERIFY(time_utils::first_frame_wait_ms(100) == 10000);
    VERIFY(time_utils::first_frame_wait_ms(INT_MAX) == INT_MAX);
    printf("[PASS] test_first_frame_wait_floor\n");
}

static void test_audio_pts_follows_encoder_spacing() {
    time_utils::AudioPtsMapper m;
    const int64_t start = 1'000'000;
    // Buffer times repeat and go backwards, as they do for multiple packets per input buffer.
    const int64_t capture[] = {start + 500'000, start + 500'000, start + 400'000, start + 530'000};
    int64_t prev = 0;
    for (int i = 0; i < 4; ++i) {
        const int64_t pts = m.map(capture[i], start, 1024 * i, 48000);
        if (i == 0) {
            VERIFY(pts == 24000);  // 0.5 s at 48 kHz
        } else {
            VERIFY(pts - prev == 1024);
        }
        prev = pts;
    }
    printf("[PASS] test_audio_pts_follows_encoder_spacing\n");
}

static void test_audio_pts_reanchors_after_reset() {
    time_utils::AudioPtsMapper m;
    const int64_t start = 2'000'000;
    VERIFY(m.map(start + 100'000, start, 5000, 48000) == 4800);
    VERIFY(m.map(start + 100'000, start, 5000 + 1024, 48000) == 4800 + 1024);

    m.reset();
    // New connection: new base, and the encoder pts keeps counting from where it was.
    const int64_t start2 = 9'000'000;
    VERIFY(m.map(start2 + 250'000, start2, 7048, 48000) == 12000);
    VERIFY(m.map(start2 + 250'000, start2, 7048 + 1024, 48000) == 12000 + 1024);

    // A capture time before the base clamps to 0 instead of going negative.
    m.reset();
    VERIFY(m.map(start2 - 10, start2, 1024, 48000) == 0);
    printf("[PASS] test_audio_pts_reanchors_after_reset\n");
}

/**
 * @brief Tests the time_utils helpers.
 * @return 0 on success (a failing VERIFY exits with status 1)
 */
int run_time_utils_tests() {
    printf("=== Time Utils Tests ===\n");
    test_first_frame_wait_floor();
    test_audio_pts_follows_encoder_spacing();
    test_audio_pts_reanchors_after_reset();
    return 0;
}
