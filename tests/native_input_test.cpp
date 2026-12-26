// Synthetic transport test. The 5.1 carrier is a coded silence frame
// (48 kHz, dialnorm -20) with a short EMDF marker in the padding.
// ID14 has one inactive object and sequence 1. No object rendering is assumed.
#include "container_scan.h"
#include "eac3_input.h"
#include "dekophony/eac3_raw.h"

#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <span>
#include <stdexcept>

namespace {

using Bytes = std::vector<std::uint8_t>;
constexpr std::array<std::uint8_t, 208> carrier = {
    0x0b, 0x77, 0x00, 0x67, 0x3f, 0x85, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
    0x03, 0x58, 0x1f, 0x00, 0x04, 0x04, 0x04, 0x01, 0x01, 0x01, 0x00, 0x40, 0x40, 0x40, 0x10, 0x10,
    0x10, 0x04, 0x04, 0x04, 0x18, 0xf9, 0xf3, 0xe7, 0xcf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xdf,
    0xf3, 0xab, 0xe7, 0xcf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xc7, 0xfc, 0xea, 0xf9, 0xf3, 0xe7,
    0xcf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf1, 0xff, 0x3a, 0xbe, 0x7c, 0xf9, 0xf3, 0xe7, 0xcf, 0x9f, 0x3e,
    0x7c, 0x7f, 0xce, 0xaf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xcf, 0x9f, 0x1f, 0xf3, 0xab, 0xe7,
    0xcf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xc7, 0xfc, 0xea, 0x00, 0x07, 0x6d, 0x01, 0xd8, 0x0e,
    0xc0, 0x76, 0xd0, 0x1d, 0x80, 0xec, 0x00, 0x03, 0xb6, 0x80, 0xec, 0x07, 0x60, 0x3b, 0x68, 0x0e,
    0xc0, 0x76, 0x00, 0x01, 0xdb, 0x40, 0x76, 0x03, 0xb0, 0x1d, 0xb4, 0x07, 0x60, 0x3b, 0x00, 0x00,
    0xed, 0xa0, 0x3b, 0x01, 0xd8, 0x0e, 0xda, 0x03, 0xb0, 0x1d, 0x80, 0x00, 0x76, 0xd0, 0x1d, 0x80,
    0xec, 0x07, 0x6d, 0x01, 0xd8, 0x0e, 0xc0, 0x00, 0x3b, 0x68, 0x0e, 0xc0, 0x76, 0x03, 0xb6, 0x80,
    0xec, 0x07, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x58, 0x38,
    0x00, 0x0b, 0x02, 0xc2, 0x02, 0x00, 0x70, 0x41, 0x00, 0x01, 0x00, 0x00, 0x80, 0x00, 0xf9, 0x56,
};

void require(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

struct Fixture {
    std::string path;
    ~Fixture() { std::remove(path.c_str()); }

    void write(const Bytes& bytes) const {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        file.close();
        require(file.good(), "write fixture");
    }
};

constexpr unsigned count = 640;  // more than two demux windows

std::vector<float> reference(std::span<const std::uint8_t> bytes, int target) {
    using namespace dekophony::eac3;
    RawOptions options;
    options.target_level = target;
    RawDecoder decoder(options);
    decoder.push(bytes);
    decoder.finish();
    RawPcm pcm;
    require(decoder.next(pcm) == RawDecoder::Result::Frame && !pcm.concealed, "valid test frame");
    require(pcm.streams[0].dialnorm[0] == 20, "test Dialnorm field");
    std::vector<float> values;
    for (double v : pcm.interleaved) values.push_back(static_cast<float>(v));
    return values;
}

// Both syncframes carry a CRC over everything after the syncword.
void update_crc(std::span<std::uint8_t> frame) {
    unsigned crc = 0;
    for (std::size_t i = 2; i < frame.size() - 2; ++i) {
        crc ^= frame[i] << 8;
        for (int bit = 0; bit < 8; ++bit)
            crc = ((crc << 1) & 0xffff) ^ ((crc & 0x8000) ? 0x8005 : 0);
    }
    frame[frame.size() - 2] = static_cast<std::uint8_t>(crc >> 8);
    frame.back() = static_cast<std::uint8_t>(crc);
}

Bytes eight_channel_frame(unsigned config, unsigned pair) {
    auto core = carrier;
    core[200] |= static_cast<std::uint8_t>(config << 2);  // joc_dmx_config_idx
    update_crc(core);

    // Two dependent channels with zero bit allocation and dither. Insert the
    // speaker pair in chanmap (bits 52..67) before computing the checksum.
    std::array<std::uint8_t, 64> dependent = {
        0x0b, 0x77, 0x40, 0x1f, 0x34, 0x85, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xa7, 0xcf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xcf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xcf,
        0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe2, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xcf, 0x9f, 0x3e, 0x7c,
        0xf9, 0xf3, 0xe7, 0xcf, 0x9f, 0x3e, 0x7c, 0xf9, 0xf3, 0xe7, 0xcf, 0x80, 0x00, 0x00, 0x00, 0x00,
    };
    dependent[7] = static_cast<std::uint8_t>(pair >> 4);
    dependent[8] = static_cast<std::uint8_t>(pair << 4);
    update_crc(dependent);
    Bytes bytes(core.begin(), core.end());
    bytes.insert(bytes.end(), dependent.begin(), dependent.end());
    return bytes;
}

void check_dialnorm(const Fixture& file, const Bytes& bytes) {
    file.write(bytes);
    const auto original = reference(bytes, 0);
    const auto normalized = reference(bytes, -31);
    require(original.size() == 8 * 1536 && normalized.size() == original.size(), "reference shape");
    // A -20 dB programme needs 11 dB of attenuation, including the extra pair.
    const double gain = std::pow(10.0, -11.0 / 20.0);
    for (unsigned ch = 0; ch < 8; ++ch) {
        double peak = 0, scaled = 0;
        for (std::size_t i = ch; i < original.size(); i += 8) {
            peak = std::max(peak, std::abs(double(original[i])));
            scaled = std::max(scaled, std::abs(double(normalized[i])));
        }
        // Coded silence has no dither in LFE, so that channel stays silent.
        if (ch == 3 && peak == 0) require(scaled == 0, "silent LFE");
        else require(peak > 0 && std::abs(scaled / peak - gain) < 1e-6, "per-channel Dialnorm gain");
    }
    for (bool enabled : {false, true}) {
        joc_decode::Settings settings;
        settings.dialnorm = enabled;
        joc_decode::Eac3Input input;
        joc_decode::Eac3Frame frame;
        std::string error;
        if (!input.open(file.path, settings, &error, {}) || !input.next(frame, &error, {}))
            throw std::runtime_error(error);
        require(frame.channels == 8 && frame.bytes == bytes, "complete eight-channel carrier");
        require(frame.pcm == (enabled ? normalized : original), "eight-channel Dialnorm");
    }
}

void exercise(const Fixture& file, joc_decode::Settings settings) {
    using namespace joc_decode;
    std::string error;
    Eac3Input input;
    Eac3Frame frame;
    settings.ffmpeg_path = "nonexistent-ffmpeg";
    if (!input.open(file.path, settings, &error, {})) throw std::runtime_error(error);
    std::vector<float> first;
    for (unsigned i = 0; i < count; ++i) {
        require(input.next(frame, &error, {}), "read frame");
        require(std::ranges::equal(frame.bytes, carrier), "compressed frame");
        require(frame.channels == 6 && frame.pcm.size() == 6 * 1536, "carrier shape");
        require(std::ranges::all_of(frame.pcm, [](float v) { return std::isfinite(v); }), "finite PCM");
        if (!i) first = frame.pcm;
    }
    require(first == reference(carrier, 0), "Dialnorm off");
    require(input.next(frame, &error, {}) && frame.bytes.empty(), "EOF");
    require(input.seek(count - 1, &error, {}), "last frame seek");
    require(input.next(frame, &error, {}) && frame.pcm == first && !frame.bytes.empty(), "decoder reset");
    require(input.next(frame, &error, {}) && frame.bytes.empty(), "drain last frame");
    require(!input.seek(10, &error, [] { return false; }), "cancel seek");
    require(input.seek(0, &error, {}), "seek after abort");
    require(input.next(frame, &error, {}) && frame.pcm == first, "rewind");

    settings.input_frame_limit = 1;
    settings.dialnorm = true;
    require(input.open(file.path, settings, &error, {}), "restart with Dialnorm");
    require(input.next(frame, &error, {}) && !frame.bytes.empty(), "read limited prefix");
    require(frame.pcm != first && frame.pcm == reference(carrier, -31), "Dialnorm on");
    require(input.next(frame, &error, {}) && frame.bytes.empty(), "limit respected");
    input.close();
    if (settings.input_kind == InputKind::kContainer) {
        settings.track_id = 7;  // AAC, not the requested E-AC-3 track
        require(!input.open(file.path, settings, &error, {}), "reject wrong native ID");
    }
}

void append_eb3(Bytes& bytes, std::span<const std::uint8_t> group) {
    // The timecode applies to the group, including any dependent substreams.
    bytes.insert(bytes.end(), {0x01, 0x10, 0, 0, 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0});
    bytes.insert(bytes.end(), group.begin(), group.end());
}

void check_eb3(const Fixture& file) {
    using namespace joc_decode;
    Bytes timed(13, 0);
    for (unsigned i = 0; i < count; ++i) append_eb3(timed, carrier);
    Settings settings;
    settings.stream_start_bytes = 13;
    settings.stream_end_bytes = timed.size();
    timed.resize(timed.size() + 128);
    file.write(timed);
    auto probe = probe_file(file.path, 0, settings.stream_start_bytes, settings.stream_end_bytes);
    require(probe.readable && probe.timecoded && probe.joc && probe.frames == count, "EB3 probe");
    require(probe.audio_bytes == count * carrier.size() && probe.duration_seconds == count * 0.032,
            "exclude tags and timecode from EB3 bitrate and duration");
    exercise(file, settings);

    const auto group = eight_channel_frame(4, 0x0004);
    timed.clear();
    append_eb3(timed, group);
    file.write(timed);
    probe = probe_file(file.path);
    require(probe.joc && probe.frames == 1 && probe.channels == 8 && probe.audio_bytes == group.size(),
            "one timecode covers both syncframes");
    std::string error;
    Eac3Input input;
    Eac3Frame frame;
    require(input.open(file.path, {}, &error, {}) && input.next(frame, &error, {}), "single EB3 group");
    require(frame.bytes == group && frame.pcm == reference(group, 0), "EB3 preserves dependent audio");
    require(input.next(frame, &error, {}) && frame.bytes.empty(), "EB3 drains exactly once");
    input.close();

    timed.pop_back();
    file.write(timed);
    require(!probe_file(file.path).readable, "reject truncated EB3");
    require(!input.open(file.path, {}, &error, {}), "reject truncated EB3 during playback");

    auto plain = carrier;
    plain[190] = 0; // Remove the EMDF syncword.
    update_crc(plain);
    timed.clear();
    append_eb3(timed, plain);
    file.write(timed);
    probe = probe_file(file.path);
    require(probe.readable && !probe.joc, "EB3 timecode alone does not imply JOC");
    append_eb3(timed, carrier);
    file.write(timed);
    require(probe_file(file.path).joc, "allow JOC after the first EB3 frame");

    file.write(group);
    probe = probe_file(file.path);
    require(probe.joc && !probe.timecoded && probe.frames == 1, "EB3 without timecode is raw");
}

void run() {
    const auto base = "native-" + std::to_string(GetCurrentProcessId());
    Fixture bare{base + ".ec3"}, mkv{base + ".mka"}, eb3{base + ".eb3"};
    check_eb3(eb3);
    // A short tagged raw stream and a Matroska file with a nonconsecutive
    // TrackNumber. Track 130 is the second audio stream, following AAC.
    Bytes raw(13, 0);
    Bytes mux{
        0x1a,0x45,0xdf,0xa3,0x8b,0x42,0x82,0x88,'m','a','t','r','o','s','k','a',
        0x18,0x53,0x80,0x67,0xff,
        0x16,0x54,0xae,0x6b,0xa0,
        0xae,0x8d,0xd7,0x81,7,0x83,0x81,2,0x86,0x85,'A','_','A','A','C',
        0xae,0x8f,0xd7,0x82,0,130,0x83,0x81,2,0x86,0x86,'A','_','E','A','C','3',
        0x1f,0x43,0xb6,0x75,0xff,0xe7,0x81,0
    };
    for (unsigned i = 0; i < count; ++i) {
        raw.insert(raw.end(), carrier.begin(), carrier.end());
        const auto ms = i * 32;
        mux.insert(mux.end(), {0xa3,0x40,213,0x40,130,static_cast<std::uint8_t>(ms >> 8),
                               static_cast<std::uint8_t>(ms),0x80});
        mux.insert(mux.end(), carrier.begin(), carrier.end());
    }
    joc_decode::Settings settings;
    settings.stream_start_bytes = 13;
    settings.stream_end_bytes = raw.size();
    raw.resize(raw.size() + 128);
    bare.write(raw);
    exercise(bare, settings);
    check_dialnorm(bare, eight_channel_frame(1, 0x0200));  // 7.1, Lrs/Rrs
    check_dialnorm(bare, eight_channel_frame(2, 0x0010));  // 5.1.2, Vhl/Vhr
    check_dialnorm(bare, eight_channel_frame(4, 0x0004));  // 5.1.2, Lts/Rts

    mkv.write(mux);
    const auto track = joc_container::scan(mkv.path);
    require(track.eac3 && track.audio_index == 1 && track.track_id == 130, "native ID vs audio ordinal");
    bool joc = false;
    std::string detail;
    require(joc_decode::probe_container_joc(mkv.path, track.track_id, &joc, &detail) && joc, "native probe");
    settings = {};
    settings.input_kind = joc_decode::InputKind::kContainer;
    settings.track_id = track.track_id;
    exercise(mkv, settings);
}

}  // namespace

int main() {
    try {
        run();
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
