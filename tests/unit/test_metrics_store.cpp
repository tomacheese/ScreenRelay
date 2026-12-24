#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include "metrics/metrics_store.hpp"
#include "test_utils.hpp"

// nlohmann/json is linked via screen_relay_lib
#include <nlohmann/json.hpp>

/** @brief RAII guard that deletes the file at scope exit. */
struct TempFileGuard {
    std::string path;
    explicit TempFileGuard(std::string p) : path(std::move(p)) {}
    ~TempFileGuard() { std::remove(path.c_str()); }
};

namespace fs = std::filesystem;

/** @brief RAII guard that recursively deletes the directory at scope exit. */
struct DirGuard {
    std::string path;
    explicit DirGuard(std::string p) : path(std::move(p)) {}
    ~DirGuard() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

static void test_set_and_save_metrics() {
    MetricsStore ms;
    ms.mark_session_start();
    ms.set_state(1, "STREAMING");
    ms.set_resolution(1, 1920, 1080);
    ms.set_current_fps(1, 59.9);
    ms.set_bitrate_kbps(1, 4000.0);
    ms.set_encoder_codec(1, "h264_nvenc");
    ms.increment_frames_received(1);
    ms.increment_frames_encoded(1);

    std::string path = "test_metrics_tmp.json";
    TempFileGuard guard(path);
    bool ok = ms.save_metrics(path);
    VERIFY_MSG(ok, "save_metrics should succeed");

    std::ifstream chk(path);
    VERIFY_MSG(chk.is_open(), "metrics file should exist");
    chk.close();

    std::ifstream f(path);
    nlohmann::json j;
    f >> j;

    VERIFY_MSG(j.contains("monitors"), "JSON should contain 'monitors'");

    printf("[PASS] test_set_and_save_metrics\n");
}

static void test_multiple_monitors() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");
    ms.set_resolution(1, 1920, 1080);
    ms.set_state(2, "CONNECTING");
    ms.set_resolution(2, 2560, 1440);

    std::string path = "test_metrics_multi_tmp.json";
    TempFileGuard guard(path);
    bool ok = ms.save_metrics(path);
    VERIFY_MSG(ok, "save_metrics for multiple monitors should succeed");

    std::ifstream f(path);
    nlohmann::json j;
    f >> j;
    f.close();

    VERIFY_MSG(j.contains("monitors"), "JSON should contain 'monitors'");
    auto& monitors = j["monitors"];
    VERIFY_MSG(monitors.size() >= 2, "Should have at least 2 monitor entries");

    printf("[PASS] test_multiple_monitors\n");
}

static void test_health_streaming_is_healthy() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");

    std::string path = "test_health_streaming_tmp.json";
    TempFileGuard guard(path);
    bool ok = ms.save_health(path);
    VERIFY_MSG(ok, "save_health should succeed");

    std::ifstream f(path);
    nlohmann::json j;
    f >> j;
    f.close();

    VERIFY_MSG(j.contains("healthy"), "JSON should contain 'healthy'");
    VERIFY_MSG(j["healthy"] == true, "STREAMING state should be healthy");

    printf("[PASS] test_health_streaming_is_healthy\n");
}

static void test_health_fatal_is_unhealthy() {
    MetricsStore ms;
    ms.set_state(1, "FATAL");

    std::string path = "test_health_fatal_tmp.json";
    TempFileGuard guard(path);
    ms.save_health(path);

    std::ifstream f(path);
    nlohmann::json j;
    f >> j;
    f.close();

    VERIFY_MSG(j.contains("healthy"), "JSON should contain 'healthy'");
    VERIFY_MSG(j["healthy"] == false, "FATAL state should not be healthy");

    printf("[PASS] test_health_fatal_is_unhealthy\n");
}

static void test_counters() {
    MetricsStore ms;
    ms.increment_frames_received(1);
    ms.increment_frames_received(1);
    ms.increment_frames_encoded(1);
    ms.increment_frames_dropped(1);
    ms.increment_rtsp_errors(1);
    ms.increment_reconnect_attempts(1);

    std::string path = "test_metrics_counters_tmp.json";
    TempFileGuard guard(path);
    bool ok = ms.save_metrics(path);
    VERIFY_MSG(ok, "save_metrics should succeed");

    std::ifstream f(path);
    nlohmann::json j;
    f >> j;
    f.close();

    VERIFY_MSG(j.contains("monitors"), "JSON should contain 'monitors'");

    // Counters are verified through the saved JSON
    bool found = false;
    for (auto& [key, val] : j["monitors"].items()) {
        if (val.contains("frames_received")) {
            VERIFY_MSG(val["frames_received"] == 2,  "frames_received should be 2");
            VERIFY_MSG(val["frames_encoded"]  == 1,  "frames_encoded should be 1");
            VERIFY_MSG(val["frames_dropped"]  == 1,  "frames_dropped should be 1");
            VERIFY_MSG(val["rtsp_errors"]     == 1,  "rtsp_errors should be 1");
            VERIFY_MSG(val["reconnect_attempts"] == 1, "reconnect_attempts should be 1");
            found = true;
            break;
        }
    }
    VERIFY_MSG(found, "Monitor 1 stats should be present in JSON");

    printf("[PASS] test_counters\n");
}

// Repeatedly replacing an existing file always leaves valid JSON and no temp file
static void test_save_replaces_existing_file() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");

    std::string path = "test_metrics_replace_tmp.json";
    TempFileGuard guard(path);
    TempFileGuard tmp_guard(path + ".tmp");

    for (int i = 0; i < 20; ++i) {
        ms.increment_frames_received(1);
        VERIFY_MSG(ms.save_metrics(path), "save_metrics should succeed when file exists");

        std::ifstream f(path);
        VERIFY_MSG(f.is_open(), "metrics file should exist after replace");
        // parse(..., false) does not throw, so an empty/partial file is reported via VERIFY_MSG
        nlohmann::json j = nlohmann::json::parse(f, nullptr, false);
        VERIFY_MSG(!j.is_discarded(), "metrics file should be valid JSON after replace");
        VERIFY_MSG(j["monitors"]["1"]["frames_received"] == i + 1,
                   "metrics file should hold the latest content");

        std::ifstream t(path + ".tmp");
        VERIFY_MSG(!t.is_open(), "temporary file should not remain");
    }

    printf("[PASS] test_save_replaces_existing_file\n");
}

// A failure before the replace step (invalid parent path) keeps the old file
static void test_save_invalid_parent_keeps_old_file() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");

    std::string path = "test_metrics_keep_tmp.json";
    TempFileGuard guard(path);
    TempFileGuard tmp_guard(path + ".tmp");
    VERIFY_MSG(ms.save_metrics(path), "initial save_metrics should succeed");

    std::string before;
    {
        std::ifstream f(path);
        before.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }

    // Treat the existing file as a directory so creating the parent directory fails
    std::string bad_path = path + "/child.json";
    VERIFY_MSG(!ms.save_metrics(bad_path), "save_metrics to an invalid path should fail");

    std::string after;
    {
        std::ifstream f(path);
        VERIFY_MSG(f.is_open(), "old metrics file should be kept after failed save");
        after.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    VERIFY_MSG(before == after, "old metrics file content should be unchanged");

    printf("[PASS] test_save_invalid_parent_keeps_old_file\n");
}

// Even when the replace itself fails, the temp file is cleaned up and the destination is kept
static void test_save_replace_failure_cleans_tmp() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");

    // With a directory as the destination, writing the temp file succeeds and only the replace fails
    std::string path = "test_metrics_dir_tmp.json";
    std::error_code ec;
    fs::remove_all(path, ec);
    VERIFY_MSG(fs::create_directories(path), "test directory should be created");
    DirGuard guard(path);
    {
        std::ofstream sentinel(fs::path(path) / "sentinel.txt");
        sentinel << "keep";
    }

    VERIFY_MSG(!ms.save_metrics(path), "save_metrics should fail when replace fails");

    VERIFY_MSG(!fs::exists(path + ".tmp"), "temporary file should be removed after replace failure");
    VERIFY_MSG(fs::is_directory(path), "existing destination should be kept after replace failure");
    VERIFY_MSG(fs::exists(fs::path(path) / "sentinel.txt"), "existing destination content should be kept");

    printf("[PASS] test_save_replace_failure_cleans_tmp\n");
}

static nlohmann::json read_health(const MetricsStore& ms, const std::string& path) {
    TempFileGuard guard(path);
    VERIFY_MSG(ms.save_health(path), "save_health should succeed");
    std::ifstream f(path);
    nlohmann::json j;
    f >> j;
    return j;
}

static void test_remove_monitor_drops_stale_entry() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");
    ms.set_state(2, "STOPPING");

    auto before = read_health(ms, "test_health_remove_before_tmp.json");
    VERIFY_MSG(before["healthy"] == false, "STOPPING monitor makes health unhealthy");

    ms.remove_monitor(2);
    auto after = read_health(ms, "test_health_remove_after_tmp.json");
    VERIFY_MSG(!after["monitors"].contains("2"), "Removed monitor must not be listed");
    VERIFY_MSG(after["monitors"].contains("1"), "Other monitors must stay");
    VERIFY_MSG(after["healthy"] == true, "Health reflects only the remaining monitors");

    printf("[PASS] test_remove_monitor_drops_stale_entry\n");
}

static void test_remove_monitor_unknown_and_last() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");
    ms.remove_monitor(7);
    auto unchanged = read_health(ms, "test_health_remove_unknown_tmp.json");
    VERIFY_MSG(unchanged["monitors"].contains("1"), "Removing an unknown monitor is a no-op");

    ms.remove_monitor(1);
    auto empty = read_health(ms, "test_health_remove_last_tmp.json");
    VERIFY_MSG(empty["monitors"].empty(), "No monitors remain");
    VERIFY_MSG(empty["healthy"] == false, "No monitors is unhealthy");

    printf("[PASS] test_remove_monitor_unknown_and_last\n");
}

static nlohmann::json load_json(const std::string& path) {
    std::ifstream f(path);
    nlohmann::json j;
    f >> j;
    return j;
}

static void test_scaled_outputs() {
    MetricsStore ms;
    ms.set_state(1, "STREAMING");
    ms.clear_scaled_outputs(9);

    const std::string path = "test_metrics_scaled_tmp.json";
    TempFileGuard guard(path);
    const std::string out = "/screen0/720p";
    auto metrics = [&] { VERIFY(ms.save_metrics(path)); return load_json(path); };
    auto health  = [&] { VERIFY(ms.save_health(path)); return load_json(path); };

    auto j = metrics();
    VERIFY(!j["monitors"].contains("9"));
    VERIFY(!j["monitors"]["1"].contains("scaled_outputs"));

    ms.set_scaled_state(1, out, "CONNECTING");
    ms.set_scaled_video(1, out, 1280, 720, "libx264");
    ms.increment_scaled_frames_sent(1, out);
    ms.increment_scaled_frames_dropped(1, out);
    ms.set_scaled_state(1, out, "FAILED");
    const nlohmann::json expected = {{"state", "FAILED"}, {"width", 1280}, {"height", 720},
                                     {"codec", "libx264"}, {"frames_sent", 1}, {"frames_dropped", 1}};
    VERIFY(metrics()["monitors"]["1"]["scaled_outputs"][out] == expected);
    j = health();
    VERIFY(j["healthy"] == false);
    VERIFY(j["monitors"]["1"]["healthy"] == true);
    VERIFY(j["monitors"]["1"]["scaled_outputs"][out]["healthy"] == false);

    ms.set_scaled_state(1, out, "STOPPED");
    VERIFY(health()["monitors"]["1"]["scaled_outputs"][out]["state"] == "STOPPED");
    ms.set_scaled_state(1, out, "CONNECTING");
    VERIFY(metrics()["monitors"]["1"]["scaled_outputs"][out]["frames_sent"] == 1);

    ms.set_scaled_state(1, out, "SKIPPED");
    ms.set_scaled_state(1, out, "STOPPED");
    const nlohmann::json skipped = {{"state", "SKIPPED"}, {"width", 0}, {"height", 0},
                                    {"codec", ""}, {"frames_sent", 1}, {"frames_dropped", 1}};
    VERIFY(metrics()["monitors"]["1"]["scaled_outputs"][out] == skipped);
    VERIFY(health()["healthy"] == true);

    ms.clear_scaled_outputs(1);
    VERIFY(!metrics()["monitors"]["1"].contains("scaled_outputs"));
    printf("[PASS] test_scaled_outputs\n");
}

/**
 * @brief Tests MetricsStore.
 * @return 0 on success (a failing VERIFY exits with status 1)
 */
int run_metrics_tests() {
    printf("=== Metrics Store Tests ===\n");
    test_remove_monitor_drops_stale_entry();
    test_remove_monitor_unknown_and_last();
    test_set_and_save_metrics();
    test_multiple_monitors();
    test_health_streaming_is_healthy();
    test_health_fatal_is_unhealthy();
    test_counters();
    test_save_replaces_existing_file();
    test_save_invalid_parent_keeps_old_file();
    test_save_replace_failure_cleans_tmp();
    test_scaled_outputs();
    return 0;
}
