#pragma once
#include "common/scaled_output.hpp"
#include "common/types.hpp"
#include "logging/log_sink.hpp"
#include "metrics/metrics_store.hpp"
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

/**
 * @brief Encodes and publishes one downscaled copy of a monitor's frames on its own thread.
 *
 * Any failure marks the output FAILED and ends the thread; the owner retries by creating a new worker.
 * Destruction joins the thread and marks the output STOPPED.
 */
class ScaledOutputWorker {
public:
    struct Params {
        int monitor = 0;
        std::string url;                     ///< Full RTSP URL
        std::string path;                    ///< Metrics key
        int src_w = 0;
        int src_h = 0;
        scaled_output::Size size{0, 0};
        EncoderConfig encoder;               ///< Already carries this output's bitrate
        RtspConfig rtsp;
        int64_t stream_start_us = 0;         ///< RTCP SR base, shared with the main stream
        std::optional<AudioCodecInfo> audio;
    };

    ScaledOutputWorker(Params params, std::shared_ptr<LogSink> log,
                       std::shared_ptr<MetricsStore> metrics);
    ~ScaledOutputWorker();

    /** @brief Queues a frame without blocking. @p time_origin_us is the main encoder's PTS origin. */
    void submit_video(std::shared_ptr<const FrameBuffer> frame, const FrameMeta& meta,
                      int64_t time_origin_us);

    /** @brief Queues an audio packet whose PTS is already mapped to the stream. */
    void submit_audio(const EncodedPacket& pkt);

private:
    /** @brief A video frame, or an audio packet when frame is null. */
    struct Item {
        std::shared_ptr<const FrameBuffer> frame;
        FrameMeta meta;
        int64_t time_origin_us = 0;
        EncodedPacket audio;
    };

    static constexpr int kMaxVideo = 2;
    static constexpr int kMaxAudio = 100;

    void push(Item item);
    bool pop(Item& out);  ///< Blocks; false when stopping
    void run();
    void fail(const std::string& message);

    const Params params_;
    std::shared_ptr<LogSink> log_;
    std::shared_ptr<MetricsStore> metrics_;

    std::mutex mutex_;               ///< Guards queue_, stop_, failed_
    std::condition_variable cv_;
    std::deque<Item> queue_;
    bool stop_   = false;
    bool failed_ = false;
    std::thread thread_;
};
