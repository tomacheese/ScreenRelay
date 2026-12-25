#include "metrics/metrics_store.hpp"
#include "common/time_utils.hpp"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <sstream>

#if defined(_WIN32)
#include <windows.h>
#endif

using json = nlohmann::json;
namespace fs = std::filesystem;

MetricsStore::MetricsStore()
    : session_start_ms_(time_utils::system_now_ms()) {}

MetricsStore::MonitorStats& MetricsStore::get_stats(int monitor_number) {
    return stats_[monitor_number];
}

void MetricsStore::set_state(int monitor_number, const std::string& state) {
    std::lock_guard<std::mutex> lk(mutex_);
    get_stats(monitor_number).state = state;
}

void MetricsStore::remove_monitor(int monitor_number) {
    std::lock_guard<std::mutex> lk(mutex_);
    stats_.erase(monitor_number);
}

void MetricsStore::set_resolution(int monitor_number, int w, int h) {
    std::lock_guard<std::mutex> lk(mutex_);
    auto& s = get_stats(monitor_number);
    s.width  = w;
    s.height = h;
}

void MetricsStore::set_current_fps(int monitor_number, double fps) {
    std::lock_guard<std::mutex> lk(mutex_);
    get_stats(monitor_number).fps = fps;
}

void MetricsStore::set_bitrate_kbps(int monitor_number, double kbps) {
    std::lock_guard<std::mutex> lk(mutex_);
    get_stats(monitor_number).bitrate_kbps = kbps;
}

void MetricsStore::set_encoder_codec(int monitor_number, const std::string& codec) {
    std::lock_guard<std::mutex> lk(mutex_);
    get_stats(monitor_number).codec = codec;
}

void MetricsStore::increment_frames_received(int monitor_number) {
    std::lock_guard<std::mutex> lk(mutex_);
    ++get_stats(monitor_number).frames_received;
}

void MetricsStore::increment_frames_encoded(int monitor_number) {
    std::lock_guard<std::mutex> lk(mutex_);
    ++get_stats(monitor_number).frames_encoded;
}

void MetricsStore::increment_frames_dropped(int monitor_number) {
    std::lock_guard<std::mutex> lk(mutex_);
    ++get_stats(monitor_number).frames_dropped;
}

void MetricsStore::increment_rtsp_errors(int monitor_number) {
    std::lock_guard<std::mutex> lk(mutex_);
    ++get_stats(monitor_number).rtsp_errors;
}

void MetricsStore::increment_reconnect_attempts(int monitor_number) {
    std::lock_guard<std::mutex> lk(mutex_);
    ++get_stats(monitor_number).reconnect_attempts;
}

void MetricsStore::clear_scaled_outputs(int monitor_number) {
    std::lock_guard<std::mutex> lk(mutex_);
    auto it = stats_.find(monitor_number);
    if (it != stats_.end()) it->second.scaled.clear();
}

void MetricsStore::set_scaled_state(int monitor_number, const std::string& path,
                                    const std::string& state) {
    std::lock_guard<std::mutex> lk(mutex_);
    auto& s = get_stats(monitor_number).scaled[path];
    if (state == "STOPPED" && s.state == "SKIPPED") return;
    s.state = state;
    if (state == "SKIPPED") {
        s.width = s.height = 0;
        s.codec.clear();
    }
}

void MetricsStore::set_scaled_video(int monitor_number, const std::string& path, int w, int h,
                                    const std::string& codec) {
    std::lock_guard<std::mutex> lk(mutex_);
    auto& s = get_stats(monitor_number).scaled[path];
    s.width  = w;
    s.height = h;
    s.codec  = codec;
}

void MetricsStore::increment_scaled_frames_sent(int monitor_number, const std::string& path) {
    std::lock_guard<std::mutex> lk(mutex_);
    ++get_stats(monitor_number).scaled[path].frames_sent;
}

void MetricsStore::increment_scaled_frames_dropped(int monitor_number, const std::string& path) {
    std::lock_guard<std::mutex> lk(mutex_);
    ++get_stats(monitor_number).scaled[path].frames_dropped;
}

void MetricsStore::mark_session_start() {
    std::lock_guard<std::mutex> lk(mutex_);
    session_start_ms_ = time_utils::system_now_ms();
}

std::string MetricsStore::build_metrics_json() const {
    json j;
    j["ts"] = time_utils::iso8601_now();

    {
        std::lock_guard<std::mutex> lk(mutex_);
        int64_t uptime_ms = time_utils::system_now_ms() - session_start_ms_;
        j["uptime_ms"] = uptime_ms;

        json monitors = json::object();
        for (const auto& [monitor_number, s] : stats_) {
            json m;
            m["state"]              = s.state;
            m["width"]              = s.width;
            m["height"]             = s.height;
            m["fps"]                = s.fps;
            m["bitrate_kbps"]       = s.bitrate_kbps;
            m["codec"]              = s.codec;
            m["frames_received"]    = s.frames_received;
            m["frames_encoded"]     = s.frames_encoded;
            m["frames_dropped"]     = s.frames_dropped;
            m["rtsp_errors"]        = s.rtsp_errors;
            m["reconnect_attempts"] = s.reconnect_attempts;
            for (const auto& [path, o] : s.scaled) {
                m["scaled_outputs"][path] = {
                    {"state", o.state}, {"width", o.width}, {"height", o.height},
                    {"codec", o.codec}, {"frames_sent", o.frames_sent},
                    {"frames_dropped", o.frames_dropped}};
            }
            monitors[std::to_string(monitor_number)] = m;
        }
        j["monitors"] = monitors;
    }

    return j.dump(2);
}

std::string MetricsStore::build_health_json() const {
    json j;
    j["ts"] = time_utils::iso8601_now();

    {
        std::lock_guard<std::mutex> lk(mutex_);

        // Top-level "healthy" is true only if monitors exist and all are healthy
        bool overall_healthy = !stats_.empty();
        json monitors = json::object();
        for (const auto& [monitor_number, s] : stats_) {
            bool healthy = (s.state == "STREAMING" || s.state == "CONNECTING");
            if (!healthy) overall_healthy = false;
            json m;
            m["healthy"] = healthy;
            m["state"]   = s.state;
            for (const auto& [path, o] : s.scaled) {
                const bool scaled_healthy = o.state != "FAILED";
                if (!scaled_healthy) overall_healthy = false;
                m["scaled_outputs"][path] = {{"healthy", scaled_healthy}, {"state", o.state}};
            }
            monitors[std::to_string(monitor_number)] = m;
        }
        j["healthy"]  = overall_healthy;
        j["monitors"] = monitors;
    }

    return j.dump(2);
}

/**
 * @brief Writes a file atomically via a temp file renamed over the target.
 *
 * Readers never see a partial file. The existing file is not deleted first, so if the
 * replace fails the old file is kept and readers never observe it missing. The temp file
 * is removed on failure.
 *
 * Only the atomicity of the replacement is guaranteed; the temp file's contents are not
 * fsynced, so durability across power loss is not guaranteed.
 * @return true on success
 */
static bool write_atomic(const std::string& path, const std::string& content) {
    std::string tmp = path + ".tmp";
    try {
        auto parent = fs::path(path).parent_path();
        if (!parent.empty())
            fs::create_directories(parent);
        bool written = false;
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (f.is_open()) {
                f << content;
                // Close explicitly: an implicit close in the destructor cannot report failure
                f.close();
                written = !f.fail();
            }
        }
        if (!written) {
            std::error_code ec;
            fs::remove(tmp, ec);
            return false;
        }

        bool replaced = false;
#if defined(_WIN32)
        // fs::rename can fail when the target exists on Windows; MoveFileExW replaces it
        // without a delete step
        replaced = MoveFileExW(fs::path(tmp).c_str(), fs::path(path).c_str(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        std::error_code ec;
        fs::rename(tmp, path, ec);
        replaced = !ec;
#endif
        if (!replaced) {
            std::error_code ec_rm;
            fs::remove(tmp, ec_rm);
        }
        return replaced;
    } catch (...) {
        std::error_code ec;
        fs::remove(tmp, ec);
        return false;
    }
}

bool MetricsStore::save_metrics(const std::string& path) const {
    if (!write_atomic(path, build_metrics_json())) {
        fprintf(stderr, "[ERROR] Failed to write metrics to: %s\n", path.c_str());
        return false;
    }
    return true;
}

bool MetricsStore::save_health(const std::string& path) const {
    if (!write_atomic(path, build_health_json())) {
        fprintf(stderr, "[ERROR] Failed to write health to: %s\n", path.c_str());
        return false;
    }
    return true;
}
