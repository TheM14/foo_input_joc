// Locate an E-AC-3 track or an MP4 AC-4 candidate before opening a decoder.
//
// The library scan can decline unrelated files without demuxing audio packets.
// It walks only the headers it needs:
//
//   MP4 / MOV  top-level boxes -> moov -> trak -> hdlr(mdia) + stsd sample entry.
//              moov may sit at the end (no faststart), so the tail is checked too.
//   Matroska   EBML header -> Segment -> Tracks -> TrackEntry -> CodecID.
//
// The audio ordinal is used for display and ordinary PCM takeover. Dekophony
// needs the native track ID to select the same track for both probe and decode.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace joc_container {

enum class Kind {
    kNone,
    kMp4,
    kMatroska,
};

const char* kind_name(Kind kind);

struct Result {
    Kind kind = Kind::kNone;
    bool eac3 = false;         // an E-AC-3 audio track is present
    bool ac4 = false;          // selected ac-4 entry, presentation still needs a probe
    unsigned audio_index = 0;  // which audio track it is, 0-based
    std::uint64_t track_id = 0;  // MP4 track_ID or Matroska TrackNumber
    double duration_seconds = 0.0;  // from the container header, 0 when not stated
    std::string codec;         // codec identifier found, for the log
    std::string detail;
};

// True when the extension belongs to a container this component looks inside.
bool is_container_extension(const char* extension);

// Reads at most max_bytes of header (plus the same amount at the end for MP4) and
// reports what it found.  Missing files, empty files and unknown containers come
// back as Kind::kNone with a detail string.
// The test harness may request a specific audio ordinal. Playback uses the
// first E-AC-3 track, otherwise the first MP4 AC-4 track.
Result scan(const std::string& path, std::size_t max_bytes = 4u * 1024u * 1024u,
            std::optional<unsigned> audio_index = {});

}  // namespace joc_container
