#include "joc_decode.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "dekophony_equal_power.h"

#include "eac3_input.h"
#include "log.h"
#include "playback_stream.h"

namespace joc_decode {
namespace {

// The core renders during the push, so a read queues about as much as it is
// about to consume rather than everything it just read.
constexpr std::uint64_t kEac3FramesPerRead = 3u;
// Rendered audio the caller has not taken yet.
constexpr std::size_t kMaxRenderedAheadSamples = 4096u;
constexpr std::size_t kFrameSamples = DEKOPHONY_FRAME_SAMPLES;

LayoutSpec renderer_layout(const char* name) {
    const char* const* channels = nullptr;
    const auto count = dekophony_equal_power_layout(name, &channels);
    return {name, count, channels};
}

const LayoutSpec* find_layout(const std::string& name) {
    std::size_t count = 0;
    const auto* layouts = layout_table(&count);
    for (std::size_t i = 0; i < count; ++i) {
        if (name == layouts[i].name) return &layouts[i];
    }
    return nullptr;
}

// Source sample a time offset names, rounded the way the core rounds a position
// (pfc::rint64, i.e. llrint: to nearest, ties to even).
std::int64_t sample_of_seconds(double seconds) {
    if (!(seconds > 0.0)) return 0;  // also catches NaN
    const double value = seconds * 48000.0;
    if (value >= 9.0e18) return 9223372036854775807LL;
    return static_cast<std::int64_t>(std::llrint(value));
}

}  // namespace

const LayoutSpec* layout_table(std::size_t* count) {
    // Preserve the Preferences order. Dekophony supplies the actual interleaved
    // channel names after the renderer has applied its internal permutation.
    static const LayoutSpec layouts[] = {
        renderer_layout("2.0"),   renderer_layout("3.1"),   renderer_layout("4.0"),
        renderer_layout("5.1"),   renderer_layout("7.1"),   renderer_layout("5.1.2"),
        renderer_layout("5.1.4"), renderer_layout("7.1.2"), renderer_layout("7.1.4"),
        renderer_layout("9.1.4"), renderer_layout("9.1.6"), renderer_layout("6.0"),
    };
    if (count) *count = sizeof(layouts) / sizeof(layouts[0]);
    return layouts;
}

unsigned speaker_channels(const std::string& layout) {
    const LayoutSpec* spec = find_layout(layout);
    return spec != nullptr ? spec->channels : 0;
}

static int channel_index(const LayoutSpec& spec, const char* name) {
    for (unsigned i = 0; i < spec.channels; ++i) {
        if (std::strcmp(spec.speakers[i], name) == 0) return static_cast<int>(i);
    }
    return -1;
}

SideRearChannels side_rear_channels(const std::string& layout) {
    SideRearChannels map;
    const LayoutSpec* spec = find_layout(layout);
    if (spec == nullptr) return map;
    map.left_side = channel_index(*spec, "Ls");
    map.right_side = channel_index(*spec, "Rs");
    map.left_rear = channel_index(*spec, "Lrs");
    map.right_rear = channel_index(*spec, "Rrs");
    return map;
}

void swap_side_rear(float* interleaved, std::size_t frames, unsigned channels,
                    const SideRearChannels& map) {
    if (interleaved == nullptr || channels == 0 || !map.complete()) return;
    int highest = map.left_side;
    if (map.right_side > highest) highest = map.right_side;
    if (map.left_rear > highest) highest = map.left_rear;
    if (map.right_rear > highest) highest = map.right_rear;
    if (static_cast<unsigned>(highest) >= channels) return;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        float* block = interleaved + frame * channels;
        std::swap(block[map.left_side], block[map.left_rear]);
        std::swap(block[map.right_side], block[map.right_rear]);
    }
}

namespace {

// (min)() is written that way because the test tools compile this file without
// NOMINMAX, and windows.h's min macro would otherwise swallow the call.
std::int32_t to_int32(const float value) {
    if (!std::isfinite(value)) {
        return (std::numeric_limits<std::int32_t>::min)();
    }
    return static_cast<std::int32_t>(value);
}

}  // namespace

Int24Block pack_int24(const float* interleaved, std::size_t count, std::uint8_t* out) {
    Int24Block block;
    for (std::size_t i = 0; i < count; ++i) {
        float value = interleaved[i];
        if (value > 1.0f) {
            value = 1.0f;
            ++block.clipped;
        } else if (value < -1.0f) {
            value = -1.0f;
            ++block.clipped;
        }
        const std::int32_t scaled = to_int32(value * 8388607.0f);
        const std::uint32_t bits = static_cast<std::uint32_t>(scaled);
        out[i * 3 + 0] = static_cast<std::uint8_t>(bits & 0xFFu);
        out[i * 3 + 1] = static_cast<std::uint8_t>((bits >> 8) & 0xFFu);
        out[i * 3 + 2] = static_cast<std::uint8_t>((bits >> 16) & 0xFFu);
        // What the host will read back is the sign-extended low 24 bits.
        std::int32_t written = static_cast<std::int32_t>(bits & 0xFFFFFFu);
        if ((written & 0x800000) != 0) written -= 0x1000000;
        const std::int32_t magnitude = (written < 0) ? -written : written;
        if (magnitude > block.peak) block.peak = magnitude;
    }
    return block;
}

std::string component_directory() {
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&component_directory), &self) == FALSE) {
        return {};
    }
    wchar_t path[4096] = {};
    const DWORD length = GetModuleFileNameW(self, path, 4096);
    if (length == 0) return {};
    const std::wstring text(path, length);
    const std::wstring::size_type slash = text.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return {};
    const std::wstring directory = text.substr(0, slash);
    const int needed = WideCharToMultiByte(CP_UTF8, 0, directory.c_str(),
                                           static_cast<int>(directory.size()), nullptr, 0,
                                           nullptr, nullptr);
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, directory.c_str(), static_cast<int>(directory.size()),
                        out.data(), needed, nullptr, nullptr);
    return out;
}

std::string resolve_hrtf_file(const Settings& settings) {
    if (!settings.hrtf_file.empty()) return settings.hrtf_file;
    const std::string directory = component_directory();
    if (directory.empty()) return {};
    return directory + "\\HRTF\\binaural.personalized_headphone";
}

struct Engine::Impl {
    PlaybackStream stream;
    Eac3Input input;
    Eac3Frame frame;
    Settings settings;
    unsigned channels = 0;
    std::uint64_t end_sample = 0;

    // Delivery timeline for this initialization or seek.
    std::uint64_t start_sample = 0;
    std::uint64_t delivered = 0;
    std::uint64_t seek_skip = 0;
    std::uint64_t frames_queued = 0;
    bool exhausted = false;
    bool flushed = false;
    bool at_end = false;

    void reset_delivery() {
        frames_queued = start_sample = delivered = seek_skip = 0;
        exhausted = flushed = at_end = false;
    }

    bool feed(std::string* error, const AbortCheck& check) {
        for (unsigned i = 0; i < kEac3FramesPerRead; ++i) {
            if (!input.next(frame, error, check)) return false;
            if (frame.bytes.empty()) {
                exhausted = true;
                break;
            }
            if (!stream.push_eac3(frame.bytes.data(), frame.bytes.size(), error) ||
                !stream.push_pcm(frame.pcm.data(), kFrameSamples, frame.channels, error))
                return false;
            ++frames_queued;
        }
        return true;
    }

    bool flush(std::string* error) {
        if (!stream.flush(error)) return false;
        flushed = true;
        dekophony_stream_status_info status;
        if (!stream.status(status, error)) return false;
        joc_log::line("core: exhausted, paired=%llu frames_in=%llu frames_out=%llu samples_out=%llu",
                      static_cast<unsigned long long>(frames_queued),
                      static_cast<unsigned long long>(status.frames_in),
                      static_cast<unsigned long long>(status.frames_out),
                      static_cast<unsigned long long>(status.samples_out));
        if (status.missing_joc_frames != 0u || status.objects_clamped_frames != 0u ||
            status.extra_container_frames != 0u ||
            status.chanmap_pair_mismatch_frames != 0u ||
            status.bed_mask_mismatch_frames != 0u) {
            joc_log::line(
                "core: metadata workarounds: missing_joc_frames=%llu "
                "objects_clamped_frames=%llu extra_container_frames=%llu "
                "chanmap_pair_mismatch_frames=%llu bed_mask_mismatch_frames=%llu",
                static_cast<unsigned long long>(status.missing_joc_frames),
                static_cast<unsigned long long>(status.objects_clamped_frames),
                static_cast<unsigned long long>(status.extra_container_frames),
                static_cast<unsigned long long>(status.chanmap_pair_mismatch_frames),
                static_cast<unsigned long long>(status.bed_mask_mismatch_frames));
        }
        return true;
    }
};

Engine::Engine() : impl_(new Impl()) {}

Engine::~Engine() {
    stop();
    delete impl_;
}

unsigned Engine::channels() const { return impl_->channels; }

void Engine::set_length(double seconds) { impl_->end_sample = sample_of_seconds(seconds); }

void Engine::stop() {
    impl_->input.close();
    impl_->stream.close();
    impl_->channels = 0;
    impl_->reset_delivery();
}

bool Engine::start(const std::string& input_path, const Settings& settings, std::string* error,
                   const AbortCheck& check) {
    stop();
    Impl& impl = *impl_;
    impl.settings = settings;
    impl.end_sample = sample_of_seconds(settings.length_seconds);
    if (!impl.input.open(input_path, settings, error, check)) return false;
    if (!impl.stream.open(PlaybackStream::Input::kJoc, settings, error)) {
        impl.input.close();
        return false;
    }
    impl.channels = impl.stream.channels();
    return true;
}

bool Engine::seek(double seconds, double total_seconds, std::string* error, const AbortCheck& check) {
    Impl& impl = *impl_;
    if (!impl.stream.is_open()) {
        if (error != nullptr) *error = "the renderer is not running";
        return false;
    }

    // Restart the decoder and renderer at the same earlier audio frame.
    // Only the output after the target sample is delivered to the host.
    const std::int64_t target = sample_of_seconds(seconds);
    std::int64_t wanted = target - static_cast<std::int64_t>(impl.settings.pipeline_delay_samples);
    if (wanted < 0) wanted = 0;
    const std::uint64_t target_frame = static_cast<std::uint64_t>(wanted) / kFrameSamples;
    const std::uint64_t preroll = impl.settings.seek_preroll_frames;
    const std::uint64_t frame = (target_frame > preroll) ? (target_frame - preroll) : 0;
    const std::uint64_t first_sample = frame * kFrameSamples;
    const std::uint64_t skip = static_cast<std::uint64_t>(wanted) - first_sample;

    const bool at_end = total_seconds > 0.0 && seconds >= total_seconds;
    if (!at_end && !impl.input.seek(frame, error, check)) return false;
    impl.reset_delivery();
    impl.at_end = at_end;
    impl.start_sample = static_cast<std::uint64_t>(wanted);
    impl.seek_skip = skip;
    if (!impl.stream.reset(error)) return false;
    joc_log::line("engine: seek %.6f s -> source sample %lld, frame %llu, drop %llu sample(s)%s",
                  seconds, static_cast<long long>(target), static_cast<unsigned long long>(frame),
                  static_cast<unsigned long long>(skip), impl.at_end ? " (at end)" : "");
    return true;
}

std::size_t Engine::read(float* destination, std::size_t frames, std::string* error,
                         const AbortCheck& check) {
    Impl& impl = *impl_;
    if (!impl.stream.is_open() || frames == 0 || impl.at_end) return 0;
    if (impl.end_sample && impl.start_sample + impl.delivered >= impl.end_sample) return 0;

    for (;;) {
        if (check && !check()) {
            if (error) *error = "playback cancelled";
            return 0;
        }
        if (!impl.exhausted) {
            dekophony_stream_status_info pending;
            if (!impl.stream.status(pending, error)) return 0;
            if (pending.buffered_samples < kMaxRenderedAheadSamples && !impl.feed(error, check))
                return 0;
        }
        // Take whatever the renderer has.
        std::size_t produced = 0;
        if (!impl.stream.pull(destination, frames, produced, error)) return 0;
        if (produced != 0u) {
            std::size_t count = produced;
            if (impl.seek_skip != 0) {
                // The renderer had to be fed from before the seek target, so the
                // samples it produces for that part are dropped before anything
                // reaches the caller: the first sample handed over is the target.
                const std::size_t drop = (impl.seek_skip < count)
                                             ? static_cast<std::size_t>(impl.seek_skip)
                                             : count;
                impl.seek_skip -= drop;
                count -= drop;
                if (count != 0) {
                    std::memmove(destination, destination + drop * impl.channels,
                                 count * impl.channels * sizeof(float));
                }
                if (count == 0) continue;  // the whole pull was pre-roll
            }
            // The renderer's binaural room tail is not part of the file: the stream
            // ends where the file ends, not later.
            if (impl.end_sample != 0) {
                const std::uint64_t from = impl.start_sample + impl.delivered;
                if (from >= impl.end_sample) return 0;
                const std::uint64_t left = impl.end_sample - from;
                if (left < count) count = static_cast<std::size_t>(left);
            }
            impl.delivered += count;
            return count;
        }
        // Rosella may need more input before returning any samples.
        if (!impl.exhausted) continue;
        if (impl.flushed || !impl.frames_queued) return 0;
        if (!impl.flush(error)) return 0;
    }
}

}  // namespace joc_decode
