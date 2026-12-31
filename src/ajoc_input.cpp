#include "ajoc_input.h"
#include "log.h"

#include <dekophony/ac4_ajoc_decoder.h>
#include <dekophony/dolby_equal_power_speaker.h>
#include <dekophony/rosella_binaural.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace joc_decode {
namespace {
using namespace dekophony;

void check_status(const Status& status) {
    if (!status.ok()) throw std::runtime_error(status.stage() + ": " + status.message());
}

class ObjectInput final : public AjocInput {
    ac4::DecodeRequest request_;
    ac4::Decoder decoder_;
    std::unique_ptr<binaural::Renderer> phones_;
    dolby_equal_power::Renderer speakers_;
    audio::ObjectAudioFrame frame_;
    std::vector<double> block_;
    std::uint64_t length_, target_ = 0, block_start_ = 0;
    unsigned channels_ = 0;
    double gain_ = 1;
    bool force_binaural_mode_ = false;
    bool drained_ = false;
    bool index_pending_ = false;

    void start_index() {
        // Reinitializing a non-playback session can leave cancellation in
        // flight. Retry on the next PCM block instead of waiting here.
        if (decoder_.index_progress().state == ac4::IndexState::Cancelling) return;
        index_pending_ = false;
        const auto status = decoder_.start_background_index();
        if (!status.ok())
            joc_log::line("decoder: A-JOC background index unavailable (%s), continuing on demand",
                          status.message().c_str());
    }

    void reset_renderer(std::uint64_t base) {
        check_status(phones_ ? phones_->reset() : speakers_.reset());
        block_.clear();
        block_start_ = base;
        drained_ = false;
    }

    bool position(const AbortCheck& check) {
        // Renderer history is separate from the decoder's own filter warm-up.
        // Preserve both the Rosella (512) and speaker (32) block phases.
        const std::uint64_t preroll = phones_ ? 81920 : 16384;
        auto base = target_ > preroll ? target_ - preroll : 0;
        base -= base % 512;
        const auto end = block_start_ + block_.size() / channels_;
        // Includes sequential reads, cached seeks and interrupted pre-roll.
        // For a short forward skip the live renderer already has more history.
        if (target_ >= block_start_ && base <= end) return true;

        const auto status = decoder_.seek(base, [&] { return check && !check(); });
        if (status.code() == DEKOPHONY_ERR_CANCELLED) return false;
        check_status(status);
        // Only a successful seek replaces the current stream. Object PTS now
        // starts at zero. Only the rendered PCM cursor is absolute.
        reset_renderer(base);
        return true;
    }

    void next_block() {
        if (drained_) throw std::runtime_error("short A-JOC presentation");
        block_start_ += block_.size() / channels_;
        block_.clear();
        bool eof = false;
        check_status(decoder_.read(frame_, eof));
        if (eof) {
            drained_ = true;
            // Rosella can still hold programme samples at decoder EOF.
            if (phones_) check_status(phones_->finish(block_));
        } else {
            // Match the reference CLI's gain on reconstructed object PCM.
            if (gain_ != 1.0)
                for (auto& x : frame_.pcm_planar) x = static_cast<float>(x * gain_);
            // Rosella keeps the selected profile until an object sends a mode
            // command. Filter only those commands, including any restored by seek.
            if (force_binaural_mode_ && frame_.metadata) {
                for (auto& object : frame_.metadata->objects)
                    for (auto& block : object.blocks)
                        block.render.binaural_mode.reset();
            }
            check_status(phones_ ? phones_->render_view(frame_.view(), block_)
                                 : speakers_.render_view(frame_.view(), block_));
        }
        if (block_.size() % channels_) throw std::runtime_error("invalid A-JOC renderer block");
    }

public:
    explicit ObjectInput(const std::string& path) {
        request_.path = path;
        check_status(decoder_.open(request_));
        length_ = decoder_.sample_count();
        if (!length_) throw std::runtime_error("A-JOC presentation length unavailable");
    }
    std::uint64_t sample_count() const override { return length_; }
    unsigned channels() const override { return channels_; }

    ~ObjectInput() override {
        // Stop scanning while the renderers unwind. Decoder owns and joins the worker.
        decoder_.cancel_background_index();
    }

    AjocIndexProgress index_progress() const override {
        const auto progress = decoder_.index_progress();
        return {progress.indexed_samples, progress.state == ac4::IndexState::Building,
                progress.state == ac4::IndexState::Complete, static_cast<int>(progress.error)};
    }

    void start(const Settings& settings, const std::string& profile, int target_level,
               bool playback) override {
        index_pending_ = false;
        if (!playback) decoder_.cancel_background_index();
        // Reuse the probe's open file and index unless the decode options change.
        if (request_.options.target_level != target_level) {
            auto request = request_;
            request.options.target_level = target_level;
            check_status(decoder_.open(request));
            request_.options.target_level = target_level;
        } else if (channels_) {
            check_status(decoder_.seek(0));
        }
        channels_ = 0;
        gain_ = std::pow(10.0, settings.gain_db / 20.0);
        force_binaural_mode_ = settings.output == Output::kBinaural && settings.force_ajoc_binaural_mode;
        phones_.reset();
        if (settings.output == Output::kBinaural) {
            if (profile.empty()) throw std::runtime_error("choose a Rosella headphone model");
            rosella::Options options;
            options.model_path = profile;
            options.profile = static_cast<rosella::Profile>(settings.binaural_mode);
            options.tail_seconds = settings.tail_seconds;
            check_status(rosella::create(options, phones_));
        } else {
            speaker::Options options;
            options.layout = settings.speaker_layout;
            check_status(speakers_.open(options));
        }
        reset_renderer(0);
        target_ = 0;
        channels_ = phones_ ? 2 : speakers_.output_channels();
        if (!channels_) throw std::runtime_error("empty A-JOC layout");
        index_pending_ = playback;
    }

    void seek(std::uint64_t sample) override { target_ = sample; }

    std::size_t read(std::span<float> output, const AbortCheck& check) override {
        if (!channels_ || output.size() < channels_)
            throw std::runtime_error("invalid A-JOC output buffer");
        if (target_ >= length_ || (check && !check())) return 0;
        if (!position(check)) return 0;
        // An object frame may produce no PCM. Advance by rendered samples
        // only, retaining the suffix of the block that contains the target.
        while (target_ - block_start_ >= block_.size() / channels_) {
            if (check && !check()) return 0;
            next_block();
        }
        if (check && !check()) return 0;
        const auto offset = static_cast<std::size_t>(target_ - block_start_) * channels_;
        const auto count = std::min(output.size(), block_.size() - offset) / channels_;
        const auto frames = static_cast<std::size_t>(std::min<std::uint64_t>(count, length_ - target_));
        std::transform(block_.begin() + offset, block_.begin() + offset + frames * channels_,
                       output.begin(), [](double x) { return static_cast<float>(x); });
        target_ += frames;
        // Only the first successful PCM delivery triggers the optional worker.
        if (index_pending_) start_index();
        return frames;
    }
};
}  // namespace

std::unique_ptr<AjocInput> AjocInput::open(const std::string& path) {
    return std::make_unique<ObjectInput>(path);
}
}  // namespace joc_decode
