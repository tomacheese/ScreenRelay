#include "config/config_loader.hpp"
#include <climits>
#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

/** @brief Parse the "encoder" section; absent keys leave @p cfg unchanged. */
static void parse_encoder(const json& j, EncoderConfig& cfg) {
    if (j.contains("codec"))           cfg.codec           = j["codec"].get<std::string>();
    if (j.contains("fallback_codecs")) {
        cfg.fallback_codecs.clear();
        for (const auto& item : j["fallback_codecs"]) {
            cfg.fallback_codecs.push_back(item.get<std::string>());
        }
    }
    if (j.contains("bitrate_kbps"))    cfg.bitrate_kbps    = j["bitrate_kbps"].get<int>();
    if (j.contains("fps"))             cfg.fps             = j["fps"].get<int>();
    if (j.contains("gop_size"))        cfg.gop_size        = j["gop_size"].get<int>();
    if (j.contains("max_b_frames"))    cfg.max_b_frames    = j["max_b_frames"].get<int>();
    if (j.contains("preset"))          cfg.preset          = j["preset"].get<std::string>();
    if (j.contains("tune"))            cfg.tune            = j["tune"].get<std::string>();
    if (j.contains("threads"))         cfg.threads         = j["threads"].get<int>();
}

/** @brief Parse the "audio" section; absent keys leave @p cfg unchanged. */
static void parse_audio(const json& j, AudioConfig& cfg) {
    if (j.contains("enabled"))       cfg.enabled       = j["enabled"].get<bool>();
    if (j.contains("source"))        cfg.source        = j["source"].get<std::string>();
    if (j.contains("device_id"))     cfg.device_id      = j["device_id"].get<std::string>();
    if (j.contains("bitrate_kbps"))  cfg.bitrate_kbps   = j["bitrate_kbps"].get<int>();
    if (j.contains("sample_rate"))   cfg.sample_rate    = j["sample_rate"].get<int>();
    if (j.contains("channels"))      cfg.channels       = j["channels"].get<int>();
}

/** @brief Parse the "rtsp" section; absent keys leave @p cfg unchanged. */
static void parse_rtsp(const json& j, RtspConfig& cfg) {
    if (j.contains("base_url"))                    cfg.base_url                    = j["base_url"].get<std::string>();
    if (j.contains("path_pattern"))                cfg.path_pattern                = j["path_pattern"].get<std::string>();
    if (j.contains("connect_timeout_ms"))          cfg.connect_timeout_ms          = j["connect_timeout_ms"].get<int>();
    if (j.contains("reconnect_delay_ms"))          cfg.reconnect_delay_ms          = j["reconnect_delay_ms"].get<int>();
    if (j.contains("reconnect_max_delay_ms"))      cfg.reconnect_max_delay_ms      = j["reconnect_max_delay_ms"].get<int>();
    if (j.contains("reconnect_backoff_multiplier"))
        cfg.reconnect_backoff_multiplier = j["reconnect_backoff_multiplier"].get<float>();
}

/** @brief Read a JSON integer in [1, INT_MAX]; false for any other type or value. */
static bool get_positive_int(const json& j, int& out) {
    if (!j.is_number_integer()) return false;
    // Large unsigned values would wrap when read as signed.
    if (j.is_number_unsigned() && j.get<uint64_t>() > INT_MAX) return false;
    const auto v = j.get<int64_t>();
    if (v <= 0 || v > INT_MAX) return false;
    out = static_cast<int>(v);
    return true;
}

/** @brief Parse and validate "scaled_outputs". Entries without bitrate_kbps get @p default_bitrate_kbps. */
static bool parse_scaled_outputs(const json& j, int default_bitrate_kbps,
                                 std::vector<ScaledOutputConfig>& out, std::string& error) {
    if (!j.is_array()) {
        error = "scaled_outputs must be an array";
        return false;
    }
    out.clear();
    for (size_t i = 0; i < j.size(); ++i) {
        const auto& e = j[i];
        const std::string at = "scaled_outputs[" + std::to_string(i) + "]";
        if (!e.is_object()) {
            error = at + " must be an object";
            return false;
        }
        if (!e.contains("monitor") || !e.contains("height")) {
            error = at + " requires \"monitor\" and \"height\"";
            return false;
        }

        ScaledOutputConfig c;
        const auto& m = e["monitor"];
        if (m == "primary") {
            c.target = ScaledOutputConfig::Target::Primary;
        } else if (m == "all") {
            c.target = ScaledOutputConfig::Target::All;
        } else if (get_positive_int(m, c.monitor_number)) {
            c.target = ScaledOutputConfig::Target::Number;
        } else {
            error = at + ".monitor must be \"primary\", \"all\" or a positive integer, got " + m.dump();
            return false;
        }
        if (!get_positive_int(e["height"], c.height)) {
            error = at + ".height must be a positive integer, got " + e["height"].dump();
            return false;
        }
        c.bitrate_kbps = default_bitrate_kbps;
        if (e.contains("bitrate_kbps") && !get_positive_int(e["bitrate_kbps"], c.bitrate_kbps)) {
            error = at + ".bitrate_kbps must be a positive integer, got " + e["bitrate_kbps"].dump();
            return false;
        }

        for (const auto& prev : out) {
            if (prev.target == c.target && prev.monitor_number == c.monitor_number &&
                prev.height == c.height) {
                error = at + " duplicates an earlier entry (monitor " + m.dump()
                        + ", height " + std::to_string(c.height) + ")";
                return false;
            }
        }
        out.push_back(c);
    }
    return true;
}

bool ConfigLoader::load(const std::string& path, AppConfig& out, std::string& error) {
    std::ifstream file(path);
    if (!file.is_open()) {
        error = "Cannot open config file: " + path;
        return false;
    }

    json j;
    try {
        file >> j;
    } catch (const json::parse_error& e) {
        error = std::string("JSON parse error: ") + e.what();
        return false;
    }

    try {
        if (j.contains("app")) {
            const auto& a = j["app"];
            if (a.contains("instance_name")) out.app.instance_name = a["instance_name"].get<std::string>();
            if (a.contains("log_dir"))        out.app.log_dir        = a["log_dir"].get<std::string>();
            if (a.contains("log_level"))      out.app.log_level      = a["log_level"].get<std::string>();
            if (a.contains("metrics_path"))   out.app.metrics_path   = a["metrics_path"].get<std::string>();
            if (a.contains("health_path"))    out.app.health_path    = a["health_path"].get<std::string>();
        }

        if (j.contains("capture")) {
            const auto& c = j["capture"];
            if (c.contains("backend"))          out.capture.backend          = c["backend"].get<std::string>();
            if (c.contains("frame_timeout_ms")) out.capture.frame_timeout_ms = c["frame_timeout_ms"].get<int>();
        }

        if (j.contains("encoder")) parse_encoder(j["encoder"], out.encoder);

        if (j.contains("rtsp")) parse_rtsp(j["rtsp"], out.rtsp);

        if (j.contains("audio")) parse_audio(j["audio"], out.audio);

        // Parsed after "encoder" so that entries inherit its bitrate.
        if (j.contains("scaled_outputs") &&
            !parse_scaled_outputs(j["scaled_outputs"], out.encoder.bitrate_kbps,
                                  out.scaled_outputs, error)) {
            return false;
        }

        if (j.contains("runtime")) {
            const auto& r = j["runtime"];
            if (r.contains("monitor_check_interval_ms")) out.runtime.monitor_check_interval_ms = r["monitor_check_interval_ms"].get<int>();
            if (r.contains("shutdown_grace_ms"))         out.runtime.shutdown_grace_ms         = r["shutdown_grace_ms"].get<int>();
            if (r.contains("emit_metrics_interval_ms"))  out.runtime.emit_metrics_interval_ms  = r["emit_metrics_interval_ms"].get<int>();
        }

    } catch (const json::type_error& e) {
        error = std::string("Config type error: ") + e.what();
        return false;
    } catch (const json::exception& e) {
        error = std::string("Config read error: ") + e.what();
        return false;
    }

    // --- Validation ---

    if (out.rtsp.base_url.empty() || out.rtsp.base_url.rfind("rtsp://", 0) != 0) {
        error = "rtsp.base_url must start with rtsp://";
        return false;
    }

    if (out.encoder.fps <= 0 || out.encoder.fps > 240) {
        error = "encoder.fps must be between 1 and 240";
        return false;
    }

    if (out.encoder.bitrate_kbps <= 0) {
        error = "encoder.bitrate_kbps must be positive";
        return false;
    }

    if (out.capture.backend != "dxgi") {
        error = "capture.backend must be \"dxgi\" (only dxgi is currently supported)";
        return false;
    }

    // 0 is allowed: return immediately
    if (out.capture.frame_timeout_ms < 0) {
        error = "capture.frame_timeout_ms must be 0 or positive";
        return false;
    }

    if (out.rtsp.connect_timeout_ms <= 0) {
        error = "rtsp.connect_timeout_ms must be positive";
        return false;
    }

    if (out.rtsp.reconnect_delay_ms <= 0) {
        error = "rtsp.reconnect_delay_ms must be positive";
        return false;
    }
    if (out.rtsp.reconnect_max_delay_ms <= 0) {
        error = "rtsp.reconnect_max_delay_ms must be positive";
        return false;
    }
    if (out.rtsp.reconnect_max_delay_ms < out.rtsp.reconnect_delay_ms) {
        error = "rtsp.reconnect_max_delay_ms must be >= rtsp.reconnect_delay_ms";
        return false;
    }
    if (out.rtsp.reconnect_backoff_multiplier < 1.0f) {
        error = "rtsp.reconnect_backoff_multiplier must be >= 1.0";
        return false;
    }

    // Audio settings are only validated when audio is enabled
    if (out.audio.enabled) {
        AudioSourceKind source_kind;
        if (!parse_audio_source_kind(out.audio.source, source_kind)) {
            error = "audio.source must be \"loopback\" or \"capture\"";
            return false;
        }
        if (out.audio.bitrate_kbps <= 0) {
            error = "audio.bitrate_kbps must be positive";
            return false;
        }
        if (out.audio.sample_rate <= 0) {
            error = "audio.sample_rate must be positive";
            return false;
        }
        if (out.audio.channels != 1 && out.audio.channels != 2) {
            error = "audio.channels must be 1 or 2";
            return false;
        }
    }

    if (out.runtime.monitor_check_interval_ms <= 0) {
        error = "runtime.monitor_check_interval_ms must be positive";
        return false;
    }
    // shutdown_grace_ms may be 0
    if (out.runtime.shutdown_grace_ms < 0) {
        error = "runtime.shutdown_grace_ms must be positive";
        return false;
    }
    if (out.runtime.emit_metrics_interval_ms <= 0) {
        error = "runtime.emit_metrics_interval_ms must be positive";
        return false;
    }

    return true;
}
