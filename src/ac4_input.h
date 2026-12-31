// AC-4 IMS playback shared by the foobar2000 input and the headless tests.
#pragma once

#include "joc_decode.h"

#include <ac4ims/decoder.h>

namespace joc_decode {

class Ac4Input {
public:
    // Validate the stream independently of the user's headphone model.
    bool probe(const std::string& path, std::string* error);
    bool is_open() const { return decoder_ != nullptr; }
    std::uint64_t sample_count() const { return decoder_->sample_count(); }
    double duration() const { return static_cast<double>(sample_count()) / ac4ims::sample_rate; }
    static std::string profile_for(const Settings& settings);
    bool binaural() const { return !profile_.empty(); }

    bool start(const Settings& settings, std::string* error);
    bool seek(double seconds, std::string* error);
    // One borrowed decoder block per call. The host supplies at least
    // frame_size stereo pairs. A zero return with an empty error means EOF.
    std::size_t read(std::span<float> output, std::string* error, const AbortCheck& check = {});

private:
    std::filesystem::path path_;
    std::unique_ptr<ac4ims::FileDecoder> decoder_;
    std::string profile_;
    int target_level_ = 0;
    double gain_ = 1.0;
    std::uint64_t decoded_until_ = 0;
};

}  // namespace joc_decode
