#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "app/scaled_output.hpp"
#include "common/errors.hpp"
#include "encoder/encoder_controller.hpp"
#include "rtsp/rtsp_publisher_client.hpp"
#include <algorithm>
#include <utility>
#include <vector>

ScaledOutputWorker::ScaledOutputWorker(Params params, std::shared_ptr<LogSink> log,
                                       std::shared_ptr<MetricsStore> metrics)
    : params_(std::move(params))
    , log_(std::move(log))
    , metrics_(std::move(metrics)) {
    metrics_->set_scaled_state(params_.monitor, params_.path, "CONNECTING");
    thread_ = std::thread(&ScaledOutputWorker::run, this);
}

ScaledOutputWorker::~ScaledOutputWorker() {
    {
        std::lock_guard<std::mutex> lk(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    thread_.join();
    metrics_->set_scaled_state(params_.monitor, params_.path, "STOPPED");
}

void ScaledOutputWorker::submit_video(std::shared_ptr<const FrameBuffer> frame,
                                      const FrameMeta& meta, int64_t time_origin_us) {
    push(Item{std::move(frame), meta, time_origin_us, {}});
}

void ScaledOutputWorker::submit_audio(const EncodedPacket& pkt) {
    if (params_.audio) push(Item{nullptr, {}, 0, pkt});
}

void ScaledOutputWorker::push(Item item) {
    const bool video = item.frame != nullptr;
    bool dropped_video = false;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        if (failed_) return;
        const auto same_kind = [video](const Item& i) { return (i.frame != nullptr) == video; };
        if (std::count_if(queue_.begin(), queue_.end(), same_kind) >= (video ? kMaxVideo : kMaxAudio)) {
            queue_.erase(std::find_if(queue_.begin(), queue_.end(), same_kind));
            dropped_video = video;
        }
        queue_.push_back(std::move(item));
    }
    if (dropped_video) metrics_->increment_scaled_frames_dropped(params_.monitor, params_.path);
    cv_.notify_one();
}

bool ScaledOutputWorker::pop(Item& out) {
    std::unique_lock<std::mutex> lk(mutex_);
    cv_.wait(lk, [this] { return stop_ || !queue_.empty(); });
    if (stop_) return false;
    out = std::move(queue_.front());
    queue_.pop_front();
    return true;
}

void ScaledOutputWorker::fail(const std::string& message) {
    log_->log_error(errors::SCALED_OUTPUT_FAILED, message,
                    {{"url", params_.url}, {"monitor", std::to_string(params_.monitor)}});
    metrics_->set_scaled_state(params_.monitor, params_.path, "FAILED");
    std::lock_guard<std::mutex> lk(mutex_);
    failed_ = true;
    queue_.clear();
}

void ScaledOutputWorker::run() {
    EncoderController encoder;
    std::string err;
    if (!encoder.init(params_.encoder,
                      static_cast<uint32_t>(params_.size.width),
                      static_cast<uint32_t>(params_.size.height),
                      err, nullptr,
                      static_cast<uint32_t>(params_.src_w),
                      static_cast<uint32_t>(params_.src_h))) {
        fail("Encoder init failed: " + err);
        return;
    }
    metrics_->set_scaled_video(params_.monitor, params_.path, params_.size.width,
                               params_.size.height, encoder.selected_codec_name());

    auto codec_info = encoder.get_codec_info();
    codec_info.stream_start_us = params_.stream_start_us;

    RtspPublisherClient client;
    if (!client.connect(params_.url, params_.rtsp, codec_info, err,
                        params_.audio ? &*params_.audio : nullptr)) {
        fail("RTSP connect failed: " + err);
        return;
    }
    log_->log_publish_started(params_.monitor, params_.url, params_.size.width,
                              params_.size.height, params_.encoder.fps);
    metrics_->set_scaled_state(params_.monitor, params_.path, "STREAMING");

    // Held so that a new frame cannot reuse the address of the last converted one.
    std::shared_ptr<const FrameBuffer> last_frame;
    bool origin_set = false;
    Item item;
    std::vector<EncodedPacket> packets;
    while (pop(item)) {
        if (!item.frame) {
            if (!client.send_audio_packet(item.audio)) {
                fail("Audio packet send failed");
                return;
            }
            continue;
        }

        const FrameBuffer& frame = *item.frame;
        if (frame.data.empty() || static_cast<int>(frame.width) != params_.src_w ||
            static_cast<int>(frame.height) != params_.src_h) {
            metrics_->increment_scaled_frames_dropped(params_.monitor, params_.path);
            continue;
        }
        if (!origin_set) {
            encoder.set_time_origin(item.time_origin_us);
            origin_set = true;
        }

        packets.clear();
        if (!encoder.encode(frame, item.meta, packets, item.frame != last_frame)) {
            fail("Encode failed");
            return;
        }
        last_frame = item.frame;

        for (const auto& pkt : packets) {
            if (!client.send_packet(pkt)) {
                fail("Video packet send failed");
                return;
            }
        }
        if (!packets.empty()) {
            metrics_->increment_scaled_frames_sent(params_.monitor, params_.path);
        }
    }
}
