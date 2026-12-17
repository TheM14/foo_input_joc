#include "playback_stream.h"

#include <windows.h>

#include "joc_decode.h"
#include "log.h"
#include "win_path.h"

namespace joc_decode {
namespace {

template <typename T>
T stream_record() {
    T record{};
    record.struct_size = sizeof(T);
    record.struct_version = DEKOPHONY_ABI_VERSION;
    return record;
}

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

bool check(dekophony_error code, const char* operation, std::string* error) {
    if (code == DEKOPHONY_OK) return true;
    const char* name = dekophony_error_name(code);
    const char* detail = dekophony_last_error_detail();
    std::string message = std::string(operation) + ": " + (name ? name : "unknown error");
    if (detail && *detail) message += std::string(": ") + detail;
    return fail(error, message);
}

}  // namespace

bool PlaybackStream::open(Input input, const Settings& settings, std::string* error) {
    close();
    const auto abi = dekophony_abi_version();
    joc_log::line("core: Dekophony %s (abi %u), component built against abi %u",
                  dekophony_version_string(), abi, static_cast<unsigned>(DEKOPHONY_ABI_VERSION));
    if (abi != DEKOPHONY_ABI_VERSION) return fail(error, "incompatible Dekophony ABI");

    input_ = input;
    const bool layout = input == Input::kPcmLayout;
    const bool binaural = layout || settings.output == Output::kBinaural;
    output_ = binaural ? DEKOPHONY_STREAM_OUT_BINAURAL : DEKOPHONY_STREAM_OUT_SPEAKER;
    auto config = stream_record<dekophony_stream_config>();
    config.input = layout ? DEKOPHONY_STREAM_IN_PCM_LAYOUT : DEKOPHONY_STREAM_IN_EAC3;
    config.output = output_;
    if (layout) config.pcm_layout = "auto";
    if (!binaural) config.speaker_layout_name = settings.speaker_layout.c_str();

    // The component historically used the JOC time base for both inputs,
    // including when a saved delay of zero selected the engine default.
    // Dekophony otherwise starts PCM_LAYOUT at sample zero.
    constexpr std::uint32_t default_offset = 1473;
    config.speaker_metadata_offset = default_offset;
    config.object_delay_samples = settings.object_delay_samples ? settings.object_delay_samples
                                                               : default_offset;
    config.gain_db = settings.gain_db;
    if (!layout) config.native_threads = settings.native_threads;

    std::string model;
    if (binaural) {
        model = resolve_hrtf_file(settings);
        if (model.empty()) return fail(error, "choose a Rosella headphone model in Preferences");
        const auto path = joc_path::to_wide_extended(model);
        const DWORD attr = GetFileAttributesW(path.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            return fail(error, "HRTF file not found: " + model);
        }
        config.personalized_headphone_path = model.c_str();
        config.binaural_mode = settings.binaural_mode;
        config.rosella_filterbank = DEKOPHONY_ROSELLA_FILTERBANK_PUBLIC;
        // Zero historically selected the five-second default. Leave the
        // explicit-tail flag clear so uncapped streams keep that response.
        config.binaural_tail_seconds = settings.tail_seconds;
    }

    if (!check(dekophony_stream_create(&config, &stream_), "cannot create render stream", error)) {
        close();
        return false;
    }
    dekophony_stream_status_info info;
    if (!status(info, error)) {
        close();
        return false;
    }
    if (info.output_channels == 0 || info.output_channels > kMaxLayoutChannels ||
        (binaural && info.output_channels != 2)) {
        close();
        return fail(error, "unexpected renderer channel count");
    }
    channels_ = info.output_channels;
    joc_log::line("core: stream created, %u output channel(s), layout=%s, hrtf=%s", channels_,
                  layout ? "auto" : settings.speaker_layout.c_str(),
                  model.empty() ? "(none)" : model.c_str());
    return true;
}

void PlaybackStream::close() {
    if (stream_) dekophony_stream_destroy(stream_);
    stream_ = nullptr;
    channels_ = 0;
}

bool PlaybackStream::status(dekophony_stream_status_info& info, std::string* error) const {
    info = stream_record<dekophony_stream_status_info>();
    return check(dekophony_stream_status(stream_, &info), "render status failed", error);
}

bool PlaybackStream::push_eac3(const std::uint8_t* bytes, std::size_t size, std::string* error) {
    if (size > UINT32_MAX) return fail(error, "E-AC-3 input block too large");
    auto block = stream_record<dekophony_stream_buffer>();
    block.kind = DEKOPHONY_STREAM_IN_EAC3;
    block.bytes = bytes;
    block.byte_count = static_cast<std::uint32_t>(size);
    std::uint32_t consumed = 0;
    if (!check(dekophony_stream_push(stream_, &block, nullptr, &consumed), "E-AC-3 push failed",
               error)) return false;
    return consumed == size || fail(error, "incomplete E-AC-3 push");
}

bool PlaybackStream::push_pcm(const float* pcm, std::size_t frames, unsigned channels,
                              std::string* error) {
    if (frames > UINT32_MAX) return fail(error, "PCM input block too large");
    auto block = stream_record<dekophony_stream_buffer>();
    block.kind = input_ == Input::kPcmLayout ? DEKOPHONY_STREAM_IN_PCM_LAYOUT
                                            : DEKOPHONY_STREAM_IN_CORE_PCM;
    block.pcm = pcm;
    block.channels = channels;
    block.sample_rate = 48000;
    block.sample_count = static_cast<std::uint32_t>(frames);
    std::uint32_t consumed = 0;
    if (!check(dekophony_stream_push(stream_, &block, &consumed, nullptr), "PCM push failed",
               error)) return false;
    return consumed == frames || fail(error, "incomplete PCM push");
}

bool PlaybackStream::pull(float* pcm, std::size_t capacity, std::size_t& produced,
                          std::string* error) {
    produced = 0;
    if (capacity > UINT32_MAX) return fail(error, "PCM output block too large");
    auto block = stream_record<dekophony_stream_buffer>();
    block.kind = output_;
    block.out_pcm = pcm;
    block.channels = channels_;
    block.sample_rate = 48000;
    block.sample_count = static_cast<std::uint32_t>(capacity);
    std::uint32_t count = 0;
    if (!check(dekophony_stream_pull(stream_, &block, &count), "pull failed", error)) return false;
    produced = count;
    return true;
}

bool PlaybackStream::flush(std::string* error) {
    return check(dekophony_stream_flush(stream_), "flush failed", error);
}

bool PlaybackStream::reset(std::string* error) {
    return check(dekophony_stream_reset(stream_), "cannot reset render stream", error);
}

}  // namespace joc_decode
