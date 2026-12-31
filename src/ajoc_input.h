// Object-based AC-4 playback. The decoder and its renderer stay in the
// static playback library, outside the SDK translation units.
#pragma once

#include "joc_decode.h"

#include <memory>
#include <span>

namespace joc_decode {

// A snapshot of the edited 48 kHz timeline, independent of the SDK and decoder headers.
struct AjocIndexProgress {
    std::uint64_t indexed_samples = 0;
    bool building = false;
    bool complete = false;
    int error = 0;
};

class AjocInput {
public:
    virtual ~AjocInput() = default;
    static std::unique_ptr<AjocInput> open(const std::string& path);
    virtual std::uint64_t sample_count() const = 0;
    virtual unsigned channels() const = 0;
    virtual void start(const Settings& settings, const std::string& profile, int target_level,
                       bool playback) = 0;
    virtual AjocIndexProgress index_progress() const = 0;
    virtual void seek(std::uint64_t sample) = 0;
    virtual std::size_t read(std::span<float> output, const AbortCheck& check) = 0;
};

}  // namespace joc_decode
