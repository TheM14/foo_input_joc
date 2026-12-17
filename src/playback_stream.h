#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "dekophony_stream.h"

namespace joc_decode {

struct Settings;

// One stream per decoder. The caller owns the input timing and the final
// duration cap. All counts here are per-channel samples, except E-AC-3 bytes.
class PlaybackStream {
public:
    enum class Input { kJoc, kPcmLayout };

    PlaybackStream() = default;
    ~PlaybackStream() { close(); }
    PlaybackStream(const PlaybackStream&) = delete;
    PlaybackStream& operator=(const PlaybackStream&) = delete;

    bool open(Input input, const Settings& settings, std::string* error);
    bool is_open() const { return stream_ != nullptr; }
    void close();
    unsigned channels() const { return channels_; }
    bool status(dekophony_stream_status_info& info, std::string* error) const;
    bool push_eac3(const std::uint8_t* bytes, std::size_t size, std::string* error);
    bool push_pcm(const float* pcm, std::size_t frames, unsigned channels, std::string* error);
    bool pull(float* pcm, std::size_t capacity, std::size_t& produced, std::string* error);
    bool flush(std::string* error);
    bool reset(std::string* error);

private:
    dekophony_stream* stream_ = nullptr;
    Input input_ = Input::kJoc;
    dekophony_stream_output output_ = DEKOPHONY_STREAM_OUT_BINAURAL;
    unsigned channels_ = 0;
};

}  // namespace joc_decode
