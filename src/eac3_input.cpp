#include "eac3_input.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <span>
#include <system_error>
#include <thread>

#include "dekophony/core_pcm.h"
#include "dekophony/eac3_demux.h"
#include "dekophony/eac3_raw.h"
#include "dekophony/eac3_reader.h"

#include "eac3_scan.h"
#include "log.h"
#include "win_path.h"

namespace joc_decode {
namespace {

namespace native = dekophony::eac3;
namespace demux = native::demux;
using Bytes = std::vector<std::uint8_t>;
using dekophony::Status;
constexpr auto kFrameSamples = dekophony::audio::kFrameSamples;
constexpr std::size_t kChunk = 64u * 1024u;

bool fail(std::string* error, const std::string& detail) {
    if (error) *error = detail;
    return false;
}

// A Blu-ray timecode precedes the whole group, never each substream.
constexpr std::size_t kEb3Header = 16;

// Search both the independent and dependent syncframes in a demuxed group.
int scan_config_idx(const std::uint8_t* data, std::size_t size) {
    std::size_t offset = 0;
    while (offset + 6u <= size) {
        const std::size_t bytes = joc_eac3::frame_bytes_at(data, size, offset);
        if (bytes == 0 || offset + bytes > size) break;
        unsigned config = 0;
        if (joc_eac3::joc_config_idx(data + offset, bytes, &config)) {
            return static_cast<int>(config);
        }
        offset += bytes;
    }
    return -1;
}

// True when the JOC configuration declares 7 core channels.
bool seven_channel_config(int config) {
    return config == 1 || config == 2 || config == 4;
}

class InputFile {
public:
    InputFile() = default;
    InputFile(const InputFile&) = delete;
    InputFile& operator=(const InputFile&) = delete;
    ~InputFile() { close(); }
    bool open(const std::string& path) {
        handle_ = CreateFileW(joc_path::to_wide_extended(path).c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        return handle_ != INVALID_HANDLE_VALUE;
    }
    std::size_t read(void* destination, std::size_t bytes) {
        if (handle_ == INVALID_HANDLE_VALUE) return 0;
        DWORD got = 0;
        if (ReadFile(handle_, destination, static_cast<DWORD>(bytes), &got, nullptr) == FALSE) {
            return 0;
        }
        return got;
    }
    bool seek(std::uint64_t offset) {
        if (handle_ == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER value{};
        value.QuadPart = static_cast<LONGLONG>(offset);
        return SetFilePointerEx(handle_, value, nullptr, FILE_BEGIN) != FALSE;
    }
    // A hint only. Dekophony validates the timecode and all frame boundaries.
    bool eb3_prefix(std::uint64_t start) {
        std::uint8_t prefix[2];
        return seek(start) && read(prefix, sizeof(prefix)) == sizeof(prefix) &&
               prefix[0] == 0x01 && prefix[1] == kEb3Header;
    }
    std::uint64_t size() const {
        LARGE_INTEGER value{};
        if (handle_ == INVALID_HANDLE_VALUE || GetFileSizeEx(handle_, &value) == FALSE) return 0;
        return static_cast<std::uint64_t>(value.QuadPart);
    }
    void close() {
        if (handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
    }

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

// EB3 uses the single elementary track (ID zero) within the untagged range.
// Container track IDs are nonzero and offsets refer to the whole file.
struct TrackRange {
    std::uint64_t id, start, end;
};

// read_at keeps Unicode and extended-length paths in the same Win32 reader.
// Cancellation is checked even while the demuxer is walking container headers.
Status demux_track(InputFile& file, TrackRange track, const AbortCheck& check,
                   const demux::Sink& sink) {
    if (track.start >= track.end)
        return Status::fail(DEKOPHONY_ERR_INPUT_FORMAT, "demux", "empty audio track");
    demux::Options options;
    options.track = track.id;
    demux::Report report;
    return demux::read_at(track.end - track.start, [&](std::uint64_t offset, std::span<std::uint8_t> dest) {
        if ((check && !check()) || !file.seek(track.start + offset)) return std::size_t{};
        return file.read(dest.data(), dest.size());
    }, options, report, [&](demux::Packet&& packet) {
        if (!track.id && report.format != demux::Format::Eb3)
            return Status::fail(DEKOPHONY_ERR_INPUT_FORMAT, "demux", "expected a Blu-ray EB3 frame");
        return sink(std::move(packet));
    });
}

Status cancelled() {
    return Status::fail(DEKOPHONY_ERR_CANCELLED, "demux", "read cancelled");
}

FileProbe probe_eb3(InputFile& file, TrackRange track, const AbortCheck& check) {
    FileProbe probe;
    probe.timecoded = true;
    const auto size = track.end - track.start;
    std::uint64_t stride = 0;
    bool constant = true;
    int config = -1;
    const auto status = demux_track(file, track, check, [&](demux::Packet&& packet) {
        if (probe.frames < 8 && config < 0)
            config = scan_config_idx(packet.payload.data(), packet.payload.size());
        const auto bytes = kEb3Header + packet.payload.size();
        if (!stride) stride = bytes;
        constant &= bytes == stride;
        ++probe.frames;
        // Keep library scans bounded for fixed-rate EB3. For an uneven
        // stream walk to EOF rather than counting partial groups as audio.
        if (probe.frames == 8 && constant && size % stride == 0 && size > stride * 8) {
            probe.frames = size / stride;
            return cancelled();
        }
        return Status::success();
    });
    if (!status.ok() && status.code() != DEKOPHONY_ERR_CANCELLED) {
        probe.detail = "EB3 demux: " + status.message();
        probe.frames = 0;
        return probe;
    }
    probe.readable = true;
    probe.joc = config >= 0;
    probe.sample_rate = 48000;
    probe.channels = seven_channel_config(config) ? 8 : 6;
    probe.audio_bytes = size - kEb3Header * probe.frames;
    probe.duration_seconds = static_cast<double>(probe.frames) * kFrameSamples / 48000.0;
    probe.detail = probe.joc ? "Blu-ray EB3 with timecode" : "no JOC in the EB3 prefix";
    return probe;
}

// Dekophony delivers packets via a synchronous callback. Keep a bounded window
// so the player can pause or stop without reading the whole track. Only the
// worker touches the file until it is joined. It never calls into foobar2000.
class ContainerReader {
public:
    ContainerReader(InputFile& file, TrackRange track)
        : worker_([this, &file, track](std::stop_token stop) {
            try {
                const auto status = demux_track(file, track, [&] { return !stop.stop_requested(); },
                    [&](demux::Packet&& packet) {
                        std::span<const std::uint8_t> data(packet.payload);
                        while (!data.empty()) {
                            std::unique_lock lock(mutex_);
                            if (!changed_.wait(lock, stop, [&] { return ready_.size() < kChunk; }) ||
                                stop.stop_requested()) return cancelled();
                            const auto n = std::min(data.size(), kChunk - ready_.size());
                            ready_.insert(ready_.end(), data.begin(), data.begin() + n);
                            data = data.subspan(n);
                            lock.unlock();
                            changed_.notify_all();
                        }
                        return Status::success();
                    });
                std::lock_guard lock(mutex_);
                if (!status.ok()) error_ = "E-AC-3 demux: " + status.message();
                done_ = true;
            } catch (...) {
                std::lock_guard lock(mutex_);
                failed_ = done_ = true;
            }
            changed_.notify_all();
        }) {}

    bool read(Bytes& chunk, std::string* error, const AbortCheck& check) {
        std::unique_lock lock(mutex_);
        while (ready_.empty() && !done_) {
            if (check && !check()) return fail(error, "container read cancelled");
            changed_.wait_for(lock, std::chrono::milliseconds(25));
        }
        if (failed_) return fail(error, "native container reader failed");
        if (!error_.empty()) return fail(error, error_);
        chunk.clear();
        chunk.swap(ready_);
        lock.unlock();
        changed_.notify_all();
        return true;
    }

private:
    std::mutex mutex_;
    std::condition_variable_any changed_;
    Bytes ready_;
    bool done_ = false;
    bool failed_ = false;
    std::string error_;
    // Destroyed first. request_stop wakes a producer blocked on a full window.
    std::jthread worker_;
};

bool valid_carrier(const std::vector<native::Speaker>& positions, bool surround51) {
    using S = native::Speaker;
    static constexpr std::array surround{S::L, S::R, S::C, S::LFE, S::Ls, S::Rs};
    static constexpr std::array rear{S::L, S::R, S::C, S::LFE, S::Lrs, S::Rrs, S::Ls, S::Rs};
    if (surround51) return std::ranges::equal(positions, surround);
    if (std::ranges::equal(positions, rear)) return true;
    // Height and top pairs follow the surrounds, unlike the rear pair in 7.1.
    return positions.size() == 8 && std::equal(surround.begin(), surround.end(), positions.begin()) &&
        ((positions[6] == S::Vhl && positions[7] == S::Vhr) ||
         (positions[6] == S::Lts && positions[7] == S::Rts));
}

}  // namespace

FileProbe probe_file(const std::string& path, std::size_t max_scan_bytes,
                     std::uint64_t start_offset, std::uint64_t end_offset,
                     const AbortCheck& check) {
    FileProbe probe;
    InputFile file;
    if (!file.open(path)) {
        probe.detail = "cannot open";
        return probe;
    }
    const auto size = end_offset ? std::min(end_offset, file.size()) : file.size();
    if (start_offset >= size) {
        probe.detail = "file too small to be E-AC-3";
        return probe;
    }
    if (file.eb3_prefix(start_offset))
        return probe_eb3(file, {0, start_offset, size}, check);
    if (!file.seek(start_offset)) {
        probe.detail = "cannot skip the leading tag area";
        return probe;
    }
    const std::uint64_t stream_bytes = size - start_offset;

    // A Media Library scan calls this for every file, so the whole stream is
    // walked only when that is cheap; otherwise the first window is enough,
    // because E-AC-3 syncframes in a stream like this are all the same size.
    const std::uint64_t kFullWalkLimit = 16u * 1024u * 1024u;
    const std::size_t window =
        (max_scan_bytes != 0) ? max_scan_bytes : 256u * 1024u;
    std::vector<std::uint8_t> buffer(static_cast<std::size_t>(
        (stream_bytes < kFullWalkLimit && stream_bytes > 0) ? stream_bytes : window));
    const std::size_t got = file.read(buffer.data(), buffer.size());
    if (got < 8) {
        probe.detail = "file too small to be E-AC-3";
        return probe;
    }

    const joc_eac3::ScanResult scan = joc_eac3::scan(buffer.data(), got, 8);
    probe.readable = true;
    probe.joc = (scan.joc == joc_eac3::JocState::kYes);
    probe.detail = scan.detail;
    if (scan.frames_examined == 0 || scan.first_frame_bytes == 0) {
        probe.detail = "not a bare E-AC-3 stream";
        return probe;
    }

    // The renderer pairs one audio frame with exactly 1536 bed samples, so the
    // stream length is counted in audio frames: a 7-channel program interleaves an
    // independent and a dependent substream, and one audio frame is two syncframes.
    const bool whole_file = (got == stream_bytes);
    std::size_t offset = 0;
    std::size_t first_audio_frame = 0;
    bool same_audio_frame_size = true;
    std::uint64_t seen = 0;
    while (true) {
        const std::size_t bytes =
            joc_eac3::audio_frame_bytes_at(buffer.data(), got, offset, whole_file);
        if (bytes == 0 || offset + bytes > got) break;
        if (seen == 0) {
            first_audio_frame = bytes;
        } else if (bytes != first_audio_frame) {
            same_audio_frame_size = false;
        }
        offset += bytes;
        ++seen;
    }

    std::uint64_t frames = 0;
    if (whole_file) {
        frames = seen;
        probe.detail = "frame count walked over the whole file";
    } else if (seen != 0 && same_audio_frame_size) {
        frames = stream_bytes / first_audio_frame;
        probe.detail = "frame count extrapolated from a constant frame size";
    } else if (offset != 0) {
        // Variable frame size: count in the window and scale by the byte ratio.
        frames = static_cast<std::uint64_t>(
            (static_cast<double>(stream_bytes) / static_cast<double>(offset)) *
            static_cast<double>(seen));
        probe.detail = "frame count estimated from a variable frame size";
    }

    probe.frames = frames;
    probe.sample_rate = 48000;
    // Core audio channel count: the 5.1 configurations give 6, the 7-channel ones 8.
    probe.channels = static_cast<unsigned>(seven_channel_config(scan.config) ? 8 : 6);
    probe.duration_seconds =
        static_cast<double>(frames) * static_cast<double>(kFrameSamples) / 48000.0;
    return probe;
}

bool probe_container_joc(const std::string& path, std::uint64_t track_id, bool* joc,
                         std::string* detail, const AbortCheck& check) {
    if (!track_id) return fail(detail, "missing container track ID");
    InputFile file;
    if (!file.open(path)) return fail(detail, "cannot open the container");
    // Eight maximum-size syncframes cover the same sniff window as a bare file.
    constexpr std::size_t limit = 8u * 4096u;
    Bytes prefix;
    const auto status = demux_track(file, {track_id, 0, file.size()}, check, [&](demux::Packet&& packet) {
        const auto n = std::min(limit - prefix.size(), packet.payload.size());
        prefix.insert(prefix.end(), packet.payload.begin(), packet.payload.begin() + n);
        return prefix.size() == limit ? cancelled() : Status::success();
    });
    if (!status.ok() && status.code() != DEKOPHONY_ERR_CANCELLED)
        return fail(detail, "E-AC-3 demux: " + status.message());
    const auto scan = joc_eac3::scan(prefix.data(), prefix.size(), 8);
    if (joc) *joc = scan.joc == joc_eac3::JocState::kYes;
    if (detail) *detail = scan.detail;
    return scan.joc != joc_eac3::JocState::kUnknown;
}

// Compressed frame boundaries, byte offsets and the decoder's time origin are
// held together. A seek resets them all before the renderer starts pre-roll.
struct Eac3Input::Impl {
    InputFile file;
    std::uint64_t track_id = 0;
    bool timecoded = false;
    std::unique_ptr<ContainerReader> container;
    std::vector<std::uint64_t> offsets;
    std::uint64_t stream_end = 0;
    std::uint64_t position = 0;
    std::uint64_t remaining = 0;
    native::FrameReader reader;
    Bytes chunk, lookahead;
    bool eof = false;

    std::unique_ptr<native::RawDecoder> decoder;
    native::RawPcm pcm;
    std::deque<Bytes> pending;
    std::uint64_t limit = 0;
    std::uint64_t decoded = 0;
    bool finished = false;
    bool surround51 = false;
    bool logged_warning = false;

    bool refill(std::string* error, const AbortCheck& check) {
        if (check && !check()) return fail(error, "E-AC-3 read cancelled");
        if (container) {
            if (!container->read(chunk, error, check)) return false;
        } else {
            chunk.resize(static_cast<std::size_t>(std::min<std::uint64_t>(remaining, kChunk)));
            if (!chunk.empty() && file.read(chunk.data(), chunk.size()) != chunk.size())
                return fail(error, "short E-AC-3 file read");
            remaining -= chunk.size();
        }
        if (chunk.empty()) {
            reader.finish();
            eof = true;
        } else {
            reader.push(chunk.data(), chunk.size());
        }
        return true;
    }

    // Keep dependent substreams with their parent. Packet and file read
    // boundaries need not coincide with a syncframe or an audio frame.
    bool group(Bytes& bytes, std::string* error, const AbortCheck& check) {
        bytes.clear();
        bytes.swap(lookahead);
        for (;;) {
            native::Frame sync;
            const auto result = reader.next(&sync);
            if (result == native::FrameReader::Next::Fail)
                return fail(error, "E-AC-3 input: " + reader.error_message());
            if (result == native::FrameReader::Next::End) {
                if (eof) break;
                if (!refill(error, check)) return false;
                continue;
            }
            if (!bytes.empty() && sync.strmtyp != 1 && sync.substreamid == 0) {
                lookahead.assign(sync.data, sync.data + sync.size);
                break;
            }
            if (bytes.size() + sync.size > kChunk)
                return fail(error, "oversized E-AC-3 audio frame");
            bytes.insert(bytes.end(), sync.data, sync.data + sync.size);
        }
        if (!bytes.empty()) {
            ++position;
            if (!track_id && position == offsets.size())
                offsets.push_back(offsets.back() + bytes.size() + (timecoded ? kEb3Header : 0));
        }
        return true;
    }

    bool restart(std::uint64_t frame, std::string* error, const AbortCheck& check) {
        if (check && !check()) return fail(error, "E-AC-3 seek cancelled");
        container.reset();
        reader = {};
        lookahead.clear();
        pending.clear();
        eof = finished = logged_warning = false;
        decoded = 0;
        if (decoder) decoder->reset();

        // MP4/Matroska resume from the track start. EB3 can restart the
        // demuxer directly at a previously visited group's timecode header.
        position = track_id ? 0 : std::min<std::uint64_t>(frame, offsets.size() - 1);
        const auto offset = track_id ? 0 : offsets[static_cast<std::size_t>(position)];
        if (offset > stream_end) return fail(error, "invalid E-AC-3 file offset");
        remaining = stream_end - offset;
        if ((track_id || timecoded) && remaining) {
            try {
                container = std::make_unique<ContainerReader>(file, TrackRange{track_id, offset, stream_end});
            } catch (const std::system_error& e) {
                return fail(error, std::string("cannot start E-AC-3 demuxer: ") + e.what());
            }
        } else if (!file.seek(offset)) return fail(error, "cannot seek E-AC-3 file");
        Bytes discard;
        while (position < frame) {
            if (check && !check()) return fail(error, "E-AC-3 seek cancelled");
            if (!group(discard, error, check)) return false;
            if (discard.empty()) break;
        }
        return true;
    }

    bool start(const std::string& path, const Settings& settings, std::string* error,
               const AbortCheck& check) {
        if (!file.open(path)) return fail(error, "cannot open the input file");
        stream_end = file.size();
        if (settings.input_kind == InputKind::kContainer) {
            track_id = settings.track_id;
            if (!track_id) return fail(error, "missing container track ID");
        } else {
            offsets.push_back(settings.stream_start_bytes);
            if (settings.stream_end_bytes) stream_end = std::min(stream_end, settings.stream_end_bytes);
            timecoded = file.eb3_prefix(settings.stream_start_bytes);
        }
        if (!restart(0, error, check)) return false;

        // Retain the prefix: JOC can first appear on a dependent substream or
        // after the opening frame. Feed these same bytes to both consumers.
        int config = -1;
        while (config < 0 && pending.size() < 8) {
            auto& bytes = pending.emplace_back();
            if (!group(bytes, error, check)) return false;
            if (bytes.empty()) break;
            config = scan_config_idx(bytes.data(), bytes.size());
        }
        if (config < 0 || config > 4) return fail(error, "missing or unsupported JOC configuration");
        surround51 = !seven_channel_config(config);
        native::RawOptions options;
        options.core_only = surround51;
        options.target_level = settings.dialnorm ? -31 : 0;
        options.drc_scale = 0;
        decoder = std::make_unique<native::RawDecoder>(options);
        limit = settings.input_frame_limit;
        if (limit && pending.size() > limit) pending.resize(static_cast<std::size_t>(limit));
        for (const auto& frame : pending) decoder->push(frame);
        joc_log::line("core: native E-AC-3, track ID=%llu, joc_dmx_config_idx=%d, "
                      "channels=%u, target_level=%d", static_cast<unsigned long long>(track_id),
                      config, surround51 ? 6u : 8u, options.target_level);
        return true;
    }

    bool next(Eac3Frame& frame, std::string* error, const AbortCheck& check) {
        frame.bytes.clear();
        using Result = native::RawDecoder::Result;
        for (;;) {
            const auto result = decoder->next(pcm);
            if (result == Result::Error)
                return fail(error, "native E-AC-3 decode: " + decoder->status().message());
            if (result == Result::End)
                return pending.empty() || fail(error, "missing E-AC-3 carrier frame");
            if (result == Result::Frame) break;
            if (finished) return fail(error, "E-AC-3 decoder requested input after EOF");

            // Some transforms need the following frame. Release compressed
            // metadata in FIFO order only once its own PCM is available.
            Bytes bytes;
            if (!limit || decoded + pending.size() < limit) {
                if (!group(bytes, error, check)) return false;
            }
            if (bytes.empty()) {
                decoder->finish();
                finished = true;
            } else {
                decoder->push(bytes);
                pending.push_back(std::move(bytes));
            }
        }

        if (pending.empty() || pcm.pts_samples != static_cast<std::int64_t>(decoded * kFrameSamples) ||
            pcm.sample_rate != 48000 || pcm.samples != kFrameSamples ||
            !valid_carrier(pcm.speakers, surround51) ||
            pcm.interleaved.size() != kFrameSamples * pcm.speakers.size())
            return fail(error, "expected a matching 48 kHz, 1536-sample JOC carrier frame");
        if (!logged_warning && (pcm.concealed || !pcm.warning.empty())) {
            joc_log::line("core: E-AC-3 frame %llu, concealed=%d, %s",
                          static_cast<unsigned long long>(decoded), pcm.concealed, pcm.warning.c_str());
            logged_warning = true;
        }
        frame.bytes = std::move(pending.front());
        pending.pop_front();
        frame.channels = static_cast<unsigned>(pcm.speakers.size());
        frame.pcm.resize(pcm.interleaved.size());
        std::transform(pcm.interleaved.begin(), pcm.interleaved.end(), frame.pcm.begin(),
                       [](double value) { return static_cast<float>(value); });
        ++decoded;
        return true;
    }
};

Eac3Input::Eac3Input() = default;
Eac3Input::~Eac3Input() = default;

bool Eac3Input::open(const std::string& path, const Settings& settings, std::string* error,
                     const AbortCheck& check) {
    close();
    auto input = std::make_unique<Impl>();
    if (!input->start(path, settings, error, check)) return false;
    impl_ = std::move(input);
    return true;
}

bool Eac3Input::seek(std::uint64_t frame, std::string* error, const AbortCheck& check) {
    return impl_->restart(frame, error, check);
}

bool Eac3Input::next(Eac3Frame& frame, std::string* error, const AbortCheck& check) {
    return impl_->next(frame, error, check);
}

void Eac3Input::close() { impl_.reset(); }

}  // namespace joc_decode
