#include <cstdio>
#include "common/scaled_output.hpp"
#include "test_utils.hpp"

using Target = ScaledOutputConfig::Target;

static void expect_size(int src_w, int src_h, int height, int w, int h) {
    const auto s = scaled_output::scaled_size(src_w, src_h, height);
    VERIFY(s.has_value());
    VERIFY(s->width == w);
    VERIFY(s->height == h);
}

static void test_scaled_size() {
    expect_size(3840, 2160, 1080, 1920, 1080);
    expect_size(1080, 1920, 720, 406, 720);    // portrait, 405 rounds up to even
    expect_size(2560, 1080, 720, 1706, 720);
    expect_size(1920, 1080, 721, 1280, 720);   // odd height
    expect_size(1920, 1080, 1, 4, 2);          // minimum height
    VERIFY(!scaled_output::scaled_size(1920, 1080, 1080));
    VERIFY(!scaled_output::scaled_size(1920, 1080, 2160));
    printf("[PASS] test_scaled_size\n");
}

static void test_resolve() {
    const std::vector<ScaledOutputConfig> cfg = {
        {Target::Primary, 0, 1080, 4000},
        {Target::All, 0, 720, 2000},
        {Target::Number, 2, 480, 1000},
    };

    auto primary = scaled_output::resolve_scaled_outputs(cfg, 1, true);
    VERIFY(primary.collisions.empty());
    VERIFY(primary.outputs.size() == 2);
    VERIFY(primary.outputs[0].path_number == 0 && primary.outputs[0].height == 1080);
    VERIFY(primary.outputs[1].path_number == 1 && primary.outputs[1].height == 720);

    auto second = scaled_output::resolve_scaled_outputs(cfg, 2, false);
    VERIFY(second.collisions.empty());
    VERIFY(second.outputs.size() == 2);
    VERIFY(second.outputs[0].path_number == 2 && second.outputs[0].height == 720);
    VERIFY(second.outputs[1].path_number == 2 && second.outputs[1].height == 480);
    printf("[PASS] test_resolve\n");
}

static void expect_collision(const std::vector<ScaledOutputConfig>& cfg, int number, bool primary,
                             int winner_path, int loser_path) {
    const auto r = scaled_output::resolve_scaled_outputs(cfg, number, primary);
    VERIFY(r.outputs.size() == 1);
    VERIFY(r.collisions.size() == 1);
    VERIFY(r.outputs[0].path_number == winner_path);
    VERIFY(r.collisions[0].path_number == loser_path);
}

static void test_resolve_collisions() {
    expect_collision({{Target::All, 0, 720, 1}, {Target::Number, 2, 720, 1}}, 2, false, 2, 2);
    expect_collision({{Target::Primary, 0, 720, 1}, {Target::Number, 1, 720, 1}}, 1, true, 0, 1);
    expect_collision({{Target::All, 0, 720, 1}, {Target::Primary, 0, 720, 1}}, 1, true, 1, 0);
    printf("[PASS] test_resolve_collisions\n");
}

static void test_paths() {
    VERIFY(scaled_output::expand_path("/live/screen{n}", 3) == "/live/screen3");
    VERIFY(scaled_output::path("/screen{n}", 0, 1080) == "/screen0/1080p");
    VERIFY(scaled_output::path("/screen{n}?jwt=x", 2, 720) == "/screen2/720p");
    VERIFY(scaled_output::query("/screen{n}?jwt={n}") == "?jwt={n}");
    VERIFY(scaled_output::query("/screen{n}").empty());
    printf("[PASS] test_paths\n");
}

int run_scaled_output_tests() {
    printf("--- scaled_output ---\n");
    test_scaled_size();
    test_resolve();
    test_resolve_collisions();
    test_paths();
    return 0;
}
