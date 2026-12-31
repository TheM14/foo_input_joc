// Link and exercise the public playback interface without an SDK, media or HRTF.
#include <ac4ims/decoder.h>
#ifdef JOC_WITH_AC4_AJOC
#include <dekophony/ac4_ajoc_decoder.h>
#endif
#include "dekophony_stream.h"
#include "dekophony_eac3.h"
#include "dekophony/eac3_demux.h"
#include "dekophony/eac3_raw.h"
#include "dekophony_equal_power.h"
#include "dekophony_joc.h"
#include "dekophony_multichannel_pcm.h"
#include "dekophony_rosella.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {

void require(bool pass, const char* operation) {
    if (!pass) throw std::runtime_error(operation);
}

void check_interfaces() {
    static_assert(DEKOPHONY_EAC3_ABI_VERSION == 2, "review the native E-AC-3 API");
    dekophony::eac3::RawDecoder decoder;
    dekophony::eac3::RawPcm pcm;
    require(decoder.next(pcm) == dekophony::eac3::RawDecoder::Result::NeedInput, "empty decoder");
    decoder.finish();
    require(decoder.next(pcm) == dekophony::eac3::RawDecoder::Result::End, "decoder EOF");
    dekophony::eac3::demux::Report report;
    require(!dekophony::eac3::demux::read_memory({}, {}, report, {}).ok(), "empty container");

    require(dekophony_abi_version() == DEKOPHONY_ABI_VERSION &&
            std::strcmp(dekophony_version_string(), DEKOPHONY_VERSION_STRING) == 0, "core version");
    require(dekophony_eac3_abi_version() == DEKOPHONY_EAC3_ABI_VERSION &&
            dekophony_joc_abi_version() == DEKOPHONY_JOC_ABI_VERSION &&
            dekophony_multichannel_pcm_abi_version() == DEKOPHONY_MULTICHANNEL_PCM_ABI_VERSION &&
            dekophony_equal_power_abi_version() == DEKOPHONY_EQUAL_POWER_ABI_VERSION &&
            dekophony_rosella_abi_version() == DEKOPHONY_ROSELLA_ABI_VERSION, "module ABI");

    ac4ims::Decoder ims;
    require(ims.delay_samples() >= 0, "IMS decoder delay");
#ifdef JOC_WITH_AC4_AJOC
    dekophony::ac4::Decoder ajoc;
    require(ajoc.open_stream().ok(), "A-JOC packet decoder");
    require(!ajoc.start_background_index().ok() && !ajoc.sample_count() &&
            ajoc.index_progress().state == dekophony::ac4::IndexState::Idle,
            "A-JOC indexing requires a file");
    ajoc.cancel_background_index();
#endif

    // A synthetic syncframe header tests the reader independently of the JOC parser.
    const std::uint8_t frame[128] = {0x0b, 0x77, 0, 63, 0x34, 0x80};
    std::size_t bytes = 0;
    require(dekophony_eac3_frame_bytes(frame, sizeof(frame), 0, &bytes) == DEKOPHONY_OK &&
            bytes == sizeof(frame), "E-AC-3 syncframe");
    require(dekophony_eac3_frame_bytes(frame, sizeof(frame) - 1, 0, &bytes) ==
            DEKOPHONY_ERR_BITSTREAM_TRUNCATED, "truncated input");

    // Public interleaved order, after the mixer's internal permutation.
    constexpr std::array expected = {"L", "R", "C", "LFE", "Lrs", "Rrs", "Ls", "Rs",
                                     "Ltf", "Rtf", "Ltr", "Rtr", "Ltm", "Rtm", "Lw", "Rw"};
    const char* const* layout = nullptr;
    require(dekophony_equal_power_layout("9.1.6", &layout) == expected.size() && layout, "9.1.6 layout");
    for (std::size_t i = 0; i < expected.size(); ++i) {
        require(std::strcmp(layout[i], expected[i]) == 0, "9.1.6 channel order");
    }
}

template <typename T>
T stream_record() {
    T record{};
    record.struct_size = sizeof(T);
    record.struct_version = DEKOPHONY_ABI_VERSION;
    return record;
}

// Test the two PCM_LAYOUT fixes without requiring a private headphone model.
// Inspect the exact samples and signed height before binaural rendering.
void check_horizontal_pcm() {
    for (const unsigned channels : {2u, 6u, 8u}) {
        dekophony_pcm_source* raw = nullptr;
        require(dekophony_multichannel_pcm_create("auto", channels, 0, nullptr, 0, &raw) ==
                DEKOPHONY_OK && raw, "PCM source");
        std::unique_ptr<dekophony_pcm_source, decltype(&dekophony_multichannel_pcm_destroy)>
            source(raw, dekophony_multichannel_pcm_destroy);
        constexpr unsigned samples = 1207;
        std::array<float, samples * 8> input{};
        input[64 * channels] = 0.5f;
        require(dekophony_multichannel_pcm_push(raw, input.data(), samples) == DEKOPHONY_OK &&
                dekophony_multichannel_pcm_finish(raw) == DEKOPHONY_OK &&
                dekophony_multichannel_pcm_ready(raw), "finish partial PCM frame");
        dekophony_object_frame frame;
        dekophony_object_frame_init(&frame);
        require(dekophony_multichannel_pcm_pull(raw, &frame) == DEKOPHONY_OK &&
                dekophony_object_frame_validate(&frame) == DEKOPHONY_OK &&
                frame.frame_samples == samples && frame.pts_samples == 0 &&
                frame.pcm_planar[samples + 64] == 0.5f, "partial PCM impulse");
        const auto* scene = frame.metadata;
        require(scene && scene->states && scene->state_count, "PCM positions");
        for (std::uint64_t i = 0; i < scene->state_count; ++i) {
            require(scene->states[i].qz == 0, "horizontal PCM source height");
        }
    }
}

void check_stream() {
    auto config = stream_record<dekophony_stream_config>();
    config.input = DEKOPHONY_STREAM_IN_PCM_LAYOUT;
    config.output = DEKOPHONY_STREAM_OUT_BINAURAL;
    dekophony_stream* raw = nullptr;
    require(dekophony_stream_create(&config, &raw) == DEKOPHONY_ERR_INVALID_CONFIG &&
            !raw && dekophony_last_error_detail() && *dekophony_last_error_detail(), "missing headphone model");

    config.output = DEKOPHONY_STREAM_OUT_SPEAKER;
    config.speaker_layout_name = "2.0";
    require(dekophony_stream_create(&config, &raw) == DEKOPHONY_OK && raw, "create");
    std::unique_ptr<dekophony_stream, decltype(&dekophony_stream_destroy)> stream(
        raw, dekophony_stream_destroy);
    constexpr std::uint32_t frames = DEKOPHONY_FRAME_SAMPLES;
    std::array<float, 2 * frames> first{}, last{}, output{};
    // Only the first block contains a late impulse. The two-sample final
    // block must be padded with silence and counted at its original length.
    first[64] = 0.375f;
    last[0] = 0.25f;
    last[3] = -0.125f;
    auto in = stream_record<dekophony_stream_buffer>();
    in.kind = config.input;
    in.channels = 2;
    in.sample_rate = 48000;
    auto out = stream_record<dekophony_stream_buffer>();
    out.kind = config.output;
    out.out_pcm = output.data();
    auto info = stream_record<dekophony_stream_status_info>();

    for (int pass = 0; pass < 2; ++pass) {
        require(dekophony_stream_status(raw, &info) == DEKOPHONY_OK && info.output_channels == 2 &&
                !info.samples_in && !info.buffered_samples && !info.ended, "empty stream");
        for (const auto count : {frames, 2u}) {
            in.pcm = (count == frames ? first : last).data();
            in.sample_count = count;
            std::uint32_t consumed = 0;
            require(dekophony_stream_push(raw, &in, &consumed, nullptr) == DEKOPHONY_OK &&
                    consumed == count, "push");
        }
        require(dekophony_stream_flush(raw) == DEKOPHONY_OK, "flush");
        for (int block = 0; block < 3; ++block) {
            out.sample_count = frames;
            std::uint32_t produced = 0;
            require(dekophony_stream_pull(raw, &out, &produced) == DEKOPHONY_OK &&
                    produced == (block < 2 ? frames : 0u) && out.sample_count == produced, "pull");
            if (produced) require(output == (block == 0 ? first : last), "stereo impulse and padding");
        }
        require(dekophony_stream_status(raw, &info) == DEKOPHONY_OK && info.ended &&
                info.samples_in == frames + 2 && info.samples_out == 2 * frames &&
                !info.buffered_samples, "accounting");
        if (!pass) require(dekophony_stream_reset(raw) == DEKOPHONY_OK, "reset");
    }
}

} // namespace

int main() try {
    check_interfaces();
    check_horizontal_pcm();
    check_stream();
    std::printf("%s, ABI %u. Static playback link OK\n", dekophony_build_info(), dekophony_abi_version());
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "Playback check failed at %s\n", error.what());
    return 1;
}
