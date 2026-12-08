#pragma once
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <optional>
#include <string>
#include <iomanip>
#include <sstream>

/** Monotonic / wall-clock helpers and ISO 8601 formatting. */
namespace time_utils {

/** @brief Monotonic (steady_clock) time in milliseconds; the epoch is unspecified, so use only for intervals. */
inline int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** @brief Monotonic (steady_clock) time in microseconds; the epoch is unspecified. */
inline int64_t now_us() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** @brief Wall-clock (system_clock) time in milliseconds since the UNIX epoch. */
inline int64_t system_now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

/**
 * @brief Wall-clock (system_clock) time in microseconds since the UNIX epoch.
 *
 * Uses the same epoch as FFmpeg's av_gettime(), so it can be compared directly
 * with RTSP start_time_realtime.
 */
inline int64_t system_now_us() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

/**
 * @brief Current UTC time as ISO 8601 with milliseconds, e.g. "2026-05-01T00:00:00.000Z".
 *
 * Returns the 1970 epoch string if the UTC conversion fails.
 */
inline std::string iso8601_now() {
    auto now       = std::chrono::system_clock::now();
    auto t         = std::chrono::system_clock::to_time_t(now);
    auto ms        = std::chrono::duration_cast<std::chrono::milliseconds>(
                         now.time_since_epoch()) % 1000;
    struct tm tm_buf{};
    bool time_ok = true;
#if defined(_WIN32)
    time_ok = (gmtime_s(&tm_buf, &t) == 0);
#else
    time_ok = (gmtime_r(&t, &tm_buf) != nullptr);
#endif
    if (!time_ok) return "1970-01-01T00:00:00.000Z";
    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%Y-%m-%dT%H:%M:%S");
    oss << '.' << std::setfill('0') << std::setw(3) << ms.count() << 'Z';
    return oss.str();
}

/**
 * @brief How long to wait for a monitor's first frame (ms).
 *
 * Returns `frame_timeout_ms * 100`, but never less than 5 s: `frame_timeout_ms` may be 0 (poll
 * without waiting), which must not make the first wait expire immediately. The result is
 * saturated to INT_MAX.
 */
inline int first_frame_wait_ms(int frame_timeout_ms) {
    constexpr int64_t kFloorMs = 5000;
    const int64_t scaled = static_cast<int64_t>(frame_timeout_ms) * 100;
    return static_cast<int>(std::min<int64_t>(std::max(scaled, kFloorMs), INT_MAX));
}

/**
 * @brief Maps audio packets to stream pts for one RTSP connection.
 *
 * The first packet is aligned to the connection's wall-clock base; every later packet keeps
 * the encoder's sample-based spacing, so pts neither jitters with buffer timing nor repeats.
 * Audio and video clock drift is not corrected.
 */
class AudioPtsMapper {
public:
    /** @brief Forgets the anchor; the next packet re-anchors (call on every (re)connect). */
    void reset() { base_pts_.reset(); }

    /**
     * @param capture_us      Wall-clock time of the packet's input buffer (us); used only for
     *                        the first packet after reset()
     * @param stream_start_us Wall-clock base of the connection (us); used only for the first
     *                        packet after reset()
     * @param encoder_pts     Sample-based pts from the AAC encoder
     * @param time_base_den   Audio time base denominator (sample rate)
     */
    int64_t map(int64_t capture_us, int64_t stream_start_us, int64_t encoder_pts,
                int time_base_den) {
        if (!base_pts_) {
            const int64_t rel_us = std::max<int64_t>(capture_us - stream_start_us, 0);
            base_pts_ = (rel_us * time_base_den) / 1000000LL - encoder_pts;
        }
        return *base_pts_ + encoder_pts;
    }

private:
    std::optional<int64_t> base_pts_;
};

/** @brief Elapsed-time measurement on steady_clock, started at construction or reset(). */
class Stopwatch {
public:
    Stopwatch() : start_(std::chrono::steady_clock::now()) {}

    void reset() { start_ = std::chrono::steady_clock::now(); }

    int64_t elapsed_ms() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start_).count();
    }

    int64_t elapsed_us() const {
        return std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start_).count();
    }

    /** @brief True once at least @p timeout_ms milliseconds have elapsed. */
    bool expired(int64_t timeout_ms) const {
        return elapsed_ms() >= timeout_ms;
    }

private:
    std::chrono::steady_clock::time_point start_;
};

} // namespace time_utils
