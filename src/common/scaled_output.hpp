#pragma once
#include "common/types.hpp"
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

/** @brief Size, selection and path rules of the scaled outputs. */
namespace scaled_output {

struct Size {
    int width;
    int height;
};

/**
 * @brief Output size for a target height, or nullopt when it would not downscale.
 *
 * The height is rounded down to even and the width to the nearest even number (ties up), both at least 2.
 */
inline std::optional<Size> scaled_size(int src_w, int src_h, int height) {
    if (height >= src_h) return std::nullopt;
    const int h = std::max(2, height & ~1);
    const int64_t w = 2 * ((static_cast<int64_t>(src_w) * h + src_h) / (2 * static_cast<int64_t>(src_h)));
    return Size{static_cast<int>(std::max<int64_t>(2, w)), h};
}

/** @brief One scaled output of a monitor. */
struct Output {
    int path_number;   ///< {n} of the path; 0 is the primary alias
    int height;        ///< Configured height
    int bitrate_kbps;
};

struct Resolved {
    std::vector<Output> outputs;
    std::vector<Output> collisions;  ///< Entries with the same height as an earlier one
};

/** @brief Entries that apply to one monitor, in config order; the first entry wins a height collision. */
inline Resolved resolve_scaled_outputs(const std::vector<ScaledOutputConfig>& configs,
                                       int monitor_number, bool is_primary) {
    Resolved r;
    for (const auto& c : configs) {
        int path_number = monitor_number;
        if (c.target == ScaledOutputConfig::Target::Primary) {
            if (!is_primary) continue;
            path_number = 0;
        } else if (c.target == ScaledOutputConfig::Target::Number && c.monitor_number != monitor_number) {
            continue;
        }
        const Output o{path_number, c.height, c.bitrate_kbps};
        const bool taken = std::any_of(r.outputs.begin(), r.outputs.end(),
                                       [&](const Output& p) { return p.height == o.height; });
        (taken ? r.collisions : r.outputs).push_back(o);
    }
    return r;
}

/** @brief path_pattern with {n} replaced by @p path_number. */
inline std::string expand_path(const std::string& path_pattern, int path_number) {
    std::string p = path_pattern;
    const auto pos = p.find("{n}");
    if (pos != std::string::npos) p.replace(pos, 3, std::to_string(path_number));
    return p;
}

/** @brief Query part of path_pattern including "?", or empty. It may carry credentials. */
inline std::string query(const std::string& path_pattern) {
    const auto pos = path_pattern.find('?');
    return pos == std::string::npos ? std::string() : path_pattern.substr(pos);
}

/** @brief URL path of a scaled output without the query, e.g. "/screen0/1080p". */
inline std::string path(const std::string& path_pattern, int path_number, int height) {
    return expand_path(path_pattern.substr(0, path_pattern.find('?')), path_number)
           + "/" + std::to_string(height) + "p";
}

}  // namespace scaled_output
