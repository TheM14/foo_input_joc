#pragma once

#include <memory>
#include <vector>

#include "joc_decode.h"

namespace joc_decode {

// One compressed audio frame (including dependent substreams) and its
// corresponding 1536 samples per channel, in the carrier's native order.
struct Eac3Frame {
    std::vector<std::uint8_t> bytes;
    std::vector<float> pcm;
    unsigned channels = 0;
};

class Eac3Input {
public:
    Eac3Input();
    ~Eac3Input();
    bool open(const std::string& path, const Settings& settings, std::string* error,
              const AbortCheck& check);
    bool seek(std::uint64_t frame, std::string* error, const AbortCheck& check);
    // Success with empty bytes means the decoder has drained.
    bool next(Eac3Frame& frame, std::string* error, const AbortCheck& check);
    void close();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace joc_decode
