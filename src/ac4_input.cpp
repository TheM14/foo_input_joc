#include "ac4_input.h"
#include "win_path.h"

#include <cmath>
#include <stdexcept>

namespace joc_decode {

bool Ac4Input::probe(const std::string& path, std::string* error) {
    error->clear();
    path_.clear();
    ajoc_.reset();
    decoder_.reset();
    profile_.clear();
    target_level_ = 0;
    try {
        path_ = joc_path::to_wide_extended(path);
        auto decoder = std::make_unique<ac4ims::FileDecoder>(path_);
        // The MP4 sample entry only says AC-4. Check the actual presentation
        // before declining other decoders, even during a library scan.
        if (decoder->read().empty()) throw std::runtime_error("empty AC-4 presentation");
        decoded_until_ = decoder->position();
        decoder->seek(0);
        decoder_ = std::move(decoder);
        return true;
    } catch (const std::exception& e) {
        *error = e.what();
    }
#ifdef JOC_WITH_AC4_AJOC
    if (path_.empty()) return false;
    try {
        ajoc_ = AjocInput::open(joc_path::to_utf8(path_.wstring()));
        error->clear();
        return true;
    } catch (const std::exception& e) {
        *error += std::string("; A-JOC: ") + e.what();
    }
#endif
    return false;
}

std::string Ac4Input::profile_for(const Settings& settings) {
    if (settings.output != Output::kBinaural) return {};
    // A clean install can play the stereo core. An explicit selection must
    // work or report the model error instead of silently changing output.
    if (!settings.hrtf_file.empty()) return settings.hrtf_file;
    auto path = resolve_hrtf_file(settings);
    if (path.empty()) return {};
    const auto attrs = GetFileAttributesW(joc_path::to_wide_extended(path).c_str());
    return attrs == INVALID_FILE_ATTRIBUTES ? std::string{} : path;
}

bool Ac4Input::start(const Settings& settings, std::string* error, bool playback) {
    error->clear();
    try {
        if (!is_open()) throw std::runtime_error("AC-4 input is not open");
        const auto profile = profile_for(settings);
        const int target_level = settings.dialnorm ? -31 : 0;
        if (ajoc_) {
            ajoc_->start(settings, profile, target_level, playback);
            profile_ = profile;
            return true;
        }
        // The probe and seek checkpoints retain the decoder's original gain.
        if (profile != profile_ || target_level != target_level_) {
            ac4ims::FileOptions options;
            options.target_level = target_level;
            if (!profile.empty()) {
                options.headphones = joc_path::to_wide_extended(profile);
                if (GetFileAttributesW(options.headphones.c_str()) == INVALID_FILE_ATTRIBUTES)
                    throw std::runtime_error("HRTF file not found: " + profile);
            }
            decoder_ = std::make_unique<ac4ims::FileDecoder>(path_, options);
            profile_ = profile;
            target_level_ = target_level;
            decoded_until_ = 0;
        }
        decoder_->seek(0);
        gain_ = std::pow(10.0, settings.gain_db / 20.0);
        return true;
    } catch (const std::exception& e) {
        *error = e.what();
        return false;
    }
}

bool Ac4Input::seek(double seconds, std::string* error) {
    error->clear();
    try {
        if (!is_open() || !std::isfinite(seconds)) throw std::runtime_error("invalid AC-4 seek");
        const auto sample = seconds <= 0 ? 0 : seconds >= duration() ? sample_count()
            : static_cast<std::uint64_t>(std::llround(seconds * ac4ims::sample_rate));
        if (ajoc_) ajoc_->seek(sample);
        else decoder_->seek(sample);
        return true;
    } catch (const std::exception& e) {
        *error = e.what();
        return false;
    }
}

std::size_t Ac4Input::read(std::span<float> output, std::string* error, const AbortCheck& check) {
    error->clear();
    try {
        if (ajoc_) return ajoc_->read(output, check);
        if (!decoder_ || output.size() < 2 * ac4ims::frame_size)
            throw std::runtime_error("invalid AC-4 input or output buffer");
        const auto target = decoder_->position();
        if (target == sample_count()) return 0;
        // FileDecoder seeks lazily. Let the host cancel a long first jump
        // while the decoder builds its exact checkpoints. Later jumps reuse them.
        constexpr std::uint64_t batch = 64 * ac4ims::frame_size;
        while (check && target > decoded_until_ + batch) {
            if (!check()) return 0;
            decoder_->seek(decoded_until_ + batch);
            decoder_->read();
            decoded_until_ = decoder_->position();
            decoder_->seek(target);
        }
        if (check && !check()) return 0;
        const auto block = decoder_->read();
        if (decoder_->position() > decoded_until_) decoded_until_ = decoder_->position();
        const auto pcm = binaural() ? block.binaural : block.stereo;
        auto* out = output.data();
        for (const auto& pair : pcm) {
            *out++ = static_cast<float>(pair[0] * gain_);
            *out++ = static_cast<float>(pair[1] * gain_);
        }
        return pcm.size();
    } catch (const std::exception& e) {
        *error = e.what();
        return 0;
    }
}

}  // namespace joc_decode
