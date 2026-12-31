// AC-4 playback shared by the foobar2000 input and the headless tests.
#pragma once

#include "ajoc_input.h"
#include "joc_decode.h"

#include <ac4ims/decoder.h>

namespace joc_decode {

class Ac4Input {
public:
    // Validate the stream independently of the user's headphone model.
    bool probe(const std::string& path, std::string* error);
    bool is_open() const { return decoder_ || ajoc_; }
    bool is_ajoc() const { return ajoc_ != nullptr; }
    unsigned channels() const { return ajoc_ ? ajoc_->channels() : 2; }
    std::uint64_t sample_count() const {
        if (ajoc_) return ajoc_->sample_count();
        return decoder_ ? decoder_->sample_count() : 0;
    }
    double duration() const { return static_cast<double>(sample_count()) / ac4ims::sample_rate; }
    static std::string profile_for(const Settings& settings);
    bool binaural() const { return !profile_.empty(); }

    // Scans, conversions and offline decoding never opt into background work.
    bool start(const Settings& settings, std::string* error, bool playback = false);
    AjocIndexProgress index_progress() const {
        return ajoc_ ? ajoc_->index_progress() : AjocIndexProgress{};
    }
    bool seek(double seconds, std::string* error);
    // Interleaved frames. IMS needs room for frame_size stereo pairs.
    // A zero return with an empty error means EOF or a cancelled read.
    std::size_t read(std::span<float> output, std::string* error, const AbortCheck& check = {});

private:
    std::filesystem::path path_;
    std::unique_ptr<AjocInput> ajoc_;
    std::unique_ptr<ac4ims::FileDecoder> decoder_;
    std::string profile_;
    int target_level_ = 0;
    double gain_ = 1.0;
    std::uint64_t decoded_until_ = 0;
};

}  // namespace joc_decode
