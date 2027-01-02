// Compare what the component hands to the SDK with a linear, uncached decode.
#include "ac4_input.h"
#include "container_scan.h"
#include "win_path.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;

void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

std::string utf8(const fs::path& path) { return joc_path::to_utf8(path.wstring()); }

void compare(const fs::path& file, const fs::path& model, double gain_db = 0, bool dialnorm = false) {
    const auto path = utf8(file);
    const auto ext = utf8(file.extension());
    if (!ext.empty() && joc_container::is_container_extension(ext.c_str() + 1)) {
        const auto scan = joc_container::scan(path);
        require(scan.ac4 && !scan.eac3 && scan.codec == "ac-4", scan.detail);
    }
    std::string error;
    joc_decode::Ac4Input input;
    require(input.probe(path, &error), error);
    joc_decode::Settings settings;
    settings.output = model.empty() ? joc_decode::Output::kSpeaker : joc_decode::Output::kBinaural;
    settings.hrtf_file = model.empty() ? "ignored-in-speaker-mode" : utf8(model);
    settings.gain_db = gain_db;
    settings.dialnorm = dialnorm;
    // IMS must still match its own decoder with the A-JOC override enabled.
    settings.force_ajoc_binaural_mode = true;
    require(input.start(settings, &error), error);
    require(input.binaural() == !model.empty(), "wrong render mode");

    ac4ims::FileOptions options;
    options.target_level = dialnorm ? -31 : 0;
    options.headphones = joc_path::to_wide_extended(model.wstring());
    const auto linear = ac4ims::decode_input(joc_path::to_wide_extended(file.wstring()), options);
    const auto n = linear.size();
    require(n != 0 && n == input.sample_count(), "wrong presentation length");
    const double gain = std::pow(10.0, gain_db / 20.0);
    std::array<float, 2 * ac4ims::frame_size> output{};
    auto seek = [&](double seconds) { require(input.seek(seconds, &error), error); };
    auto verify = [&](std::size_t pos, std::size_t count) {
        const auto end = (std::min)(n, pos + count);
        while (pos < end) {
            const auto got = input.read(output, &error, [] { return true; });
            require(error.empty(), error);
            require(got && got <= n - pos, "unexpected block size");
            for (std::size_t i = 0; i < got; ++i) {
                const auto& pair = linear[pos + i];
                const float expected[] = {static_cast<float>(pair[0] * gain),
                                          static_cast<float>(pair[1] * gain)};
                if (std::memcmp(expected, output.data() + 2 * i, sizeof(expected)))
                    throw std::runtime_error("PCM differs at sample " + std::to_string(pos + i));
            }
            pos += got;
        }
        if (pos == n)
            require(input.read(output, &error) == 0 && error.empty(), "missing clean EOF");
    };

    if (n > 3 * 64 * ac4ims::frame_size) {
        seek((n - 1) / 48000.0);
        int polls = 0;
        require(input.read(output, &error, [&] { return ++polls < 2; }) == 0 &&
                    polls == 2 && error.empty(), "cold seek was not cancellable");
        verify(n - 1, 1);
    }
    require(input.start(settings, &error), error);
    verify(0, n);
    const std::size_t points[] = {n - 1, 1, 2047, 2048, 2049, n / 2, 64 * 2048 - 1,
                                  64 * 2048, 64 * 2048 + 1, n / 3, n * 3 / 4, 0};
    unsigned checked = 0;
    for (auto pos : points) {
        if (pos >= n) continue;
        seek(pos / 48000.0);
        verify(pos, 6161);
        ++checked;
    }
    seek(input.duration());
    verify(n, 0);
    seek(input.duration() + 1);
    verify(n, 0);
    seek(-1.0);
    verify(0, 1);
    require(!input.seek(std::numeric_limits<double>::quiet_NaN(), &error), "accepted NaN");
    if (dialnorm) {
        // Switch off and back on with the same HRTF, after building checkpoints.
        settings.dialnorm = false;
        require(input.start(settings, &error), error);
        options.target_level = 0;
        const auto bypass = ac4ims::decode_input(file, options);
        require(bypass.size() == n && bypass != linear, "fixture needs a non-unity Dialnorm gain");
        const auto got = input.read(output, &error);
        require(error.empty() && got && got <= n, "missing bypass audio");
        for (std::size_t i = 0; i < got; ++i)
            for (int ch = 0; ch < 2; ++ch)
                require(output[2 * i + ch] == static_cast<float>(bypass[i][ch] * gain),
                        "stale Dialnorm after restart");
        settings.dialnorm = true;
        require(input.start(settings, &error), error);
        verify(0, n);
    }
    std::cout << (model.empty() ? "stereo" : "binaural") << " " << n
              << " pairs, " << checked << " seeks, exact float32\n";
}

#ifdef JOC_WITH_AC4_AJOC
// Accept an external A-JOC fixture. Keep only a short prefix even for a full album track.
void compare_ajoc(const fs::path& file, const fs::path& model) {
    using namespace joc_decode;
    Ac4Input input;
    std::string error;
    require(input.probe(utf8(file), &error), error);
    require(input.is_ajoc() && input.sample_count(), "not an A-JOC presentation");
    auto require_no_worker = [&](bool cached_index) {
        const auto progress = input.index_progress();
        require(!progress.building && progress.complete == cached_index && !progress.error,
                "unexpected A-JOC background scan");
    };
    require_no_worker(false);
    Settings settings;
    settings.output = model.empty() ? Output::kSpeaker : Output::kBinaural;
    settings.speaker_layout = "7.1.4";
    settings.hrtf_file = utf8(model);
    const auto frames = static_cast<std::size_t>(
        (std::min<std::uint64_t>)(input.sample_count(), 8 * ac4ims::sample_rate));
    const unsigned ch = model.empty() ? 12 : 2;
    std::vector<float> linear(ch * frames), block(ch * 777);
    // Restart the same input with metadata, forced near, then metadata again.
    struct Run { bool dialnorm, force_mode; };
    for (auto run : {Run{false, false}, Run{false, true}, Run{true, false}}) {
        if (model.empty() && run.force_mode) continue;
        // Short tracks can finish indexing during the previous run. A mode
        // change reuses that index, while a Dialnorm change reopens the decoder.
        const bool cached_index = settings.dialnorm == run.dialnorm && input.index_progress().complete;
        settings.dialnorm = run.dialnorm;
        settings.gain_db = run.dialnorm ? -6.0 : 0.0;
        settings.binaural_mode = run.force_mode ? 1 : 3;
        settings.force_ajoc_binaural_mode = run.force_mode;
        require(input.start(settings, &error), error);
        require(input.channels() == ch && input.binaural() == !model.empty(), "wrong A-JOC output");
        for (std::size_t pos = 0; pos < frames;) {
            const auto got = input.read(std::span(linear).subspan(ch * pos), &error);
            require(got && pos + got <= frames && error.empty(), "short A-JOC output");
            pos += got;
        }
        if (frames == input.sample_count())
            require(!input.read(block, &error) && error.empty(), "expected A-JOC EOF");
        require_no_worker(cached_index);
        // A saved headphone preference must not affect speaker PCM.
        if (model.empty()) settings.force_ajoc_binaural_mode = true;
        require(input.start(settings, &error, true), error);
        require_no_worker(cached_index);
        require(!input.read(block, &error, [] { return false; }) && error.empty(),
                "cancelled first read delivered audio");
        require_no_worker(cached_index);
        auto verify = [&](std::size_t pos, std::size_t count) {
            const auto end = (std::min)(frames, pos + count);
            while (pos < end) {
                auto window = std::span(block).first((std::min)(block.size(), ch * (end - pos)));
                const auto got = input.read(window, &error);
                require(got && pos + got <= end && error.empty(), "missing A-JOC seek output");
                // Restarted filters may differ slightly from continuous playback.
                for (std::size_t i = 0; i < ch * got; ++i) {
                    const auto diff = std::abs(linear[ch * pos + i] - block[i]);
                    if (!std::isfinite(diff) || diff > 2e-6f)
                        throw std::runtime_error("A-JOC seek differs at sample " +
                                                 std::to_string(pos + i / ch));
                }
                pos += got;
            }
        };
        verify(0, 1);
        const auto index = input.index_progress();
        require(!index.error && (index.building || index.complete) &&
                    index.indexed_samples <= input.sample_count(),
                "missing A-JOC background index after first PCM");
        if (frames >= 8 * ac4ims::sample_rate) {
            constexpr auto target = 6 * ac4ims::sample_rate + 137;
            auto cancel_seek = [&] {
                int polls = 0;
                require(!input.read(block, &error, [&] { return ++polls < 4; }) &&
                            error.empty() && polls == 4, "A-JOC seek ignored cancellation");
            };
            require(input.seek(target / 48000., &error), error);
            cancel_seek();
            cancel_seek();
            // A cancelled decoder seek keeps the original rendered block usable.
            require(input.seek(1 / 48000., &error), error);
            verify(1, 37);
            require(input.seek(2.0, &error) && input.seek(target / 48000., &error), error);
            cancel_seek();
            verify(target, ac4ims::sample_rate);
        }
        for (auto pos : {frames / 2, frames / 5, frames - 1, std::size_t{0}}) {
            require(input.seek(pos / 48000., &error), error);
            require(!input.read(block, &error, [] { return false; }) && error.empty(),
                    "A-JOC read ignored cancellation");
            verify(pos, 4097);
        }
        require(input.seek(input.duration(), &error), error);
        require(!input.read(block, &error) && error.empty(), "A-JOC seek past EOF");
        require(input.seek(0, &error), error);
        verify(0, 777);
        require(input.start(settings, &error), error);
        require(!input.index_progress().building, "scan continued in offline session");
        verify(0, 777);
    }
    std::cout << "A-JOC " << ch << " channels, " << frames << " frames checked\n";
}
#endif

void synthetic(const fs::path& dir) {
    const auto phones = dir / "synthetic.personalized_headphone";
    const auto raw = dir / "synthetic.ac4";
    const auto mov = dir / "fragment.mov";
    const auto edit = dir / "edit.m4a";
    compare(raw, {});
    compare(raw, phones, -6.25);
    // The gap in IMS updates spans the 64-frame seek checkpoint.
    compare(dir / "hold.ac4", phones);
    // A-SPX recovery spans a spatial update and the checkpoint at frame 64.
    compare(dir / "recovery.ac4", {});
    compare(dir / "recovery.ac4", phones);
    compare(mov, phones);
    compare(mov, {}, 0, true);
    compare(mov, phones, -6, true);
    compare(edit, {});
    compare(edit, phones);

    std::string error;
    joc_decode::Ac4Input input;
    require(!input.probe(utf8(phones), &error) && !input.is_open() && !error.empty(),
            "accepted an invalid stream");
    require(input.probe(utf8(raw), &error), error);
    joc_decode::Settings settings;
    settings.hrtf_file = utf8(dir / "missing.personalized_headphone");
    require(!input.start(settings, &error) && !error.empty(), "ignored explicit missing model");
    settings.hrtf_file = utf8(phones);
    require(input.start(settings, &error) && input.binaural(), "could not select binaural");
    settings.output = joc_decode::Output::kSpeaker;
    require(input.start(settings, &error) && !input.binaural(), "could not return to stereo");

    // The sample entry alone cannot establish that the payload is IMS.
    std::ifstream stream(edit, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(stream)), {});
    const auto pos = bytes.rfind("ac-4");
    require(pos != std::string::npos, "no ac-4 sample entry");
    require(bytes.substr(4, 4) == "mdat", "unexpected synthetic media layout");
    bytes[8] = 0;
    const auto invalid = dir / "unsupported.mp4";
    std::ofstream(invalid, std::ios::binary) << bytes;
    require(joc_container::scan(utf8(invalid)).ac4, "missed AC-4 sample entry");
    require(!input.probe(utf8(invalid), &error) && !input.is_open() && !error.empty(),
            "accepted invalid AC-4 payload");

    // The same container with an AAC sample entry belongs to another decoder.
    bytes.replace(pos, 4, "mp4a");
    auto aac = dir / "other.m4a";
    std::ofstream(aac, std::ios::binary) << bytes;
    const auto scan = joc_container::scan(utf8(aac));
    require(!scan.eac3 && !scan.ac4, "claimed an AAC track");
}
}  // namespace

int wmain(int argc, wchar_t** argv) try {
#ifdef JOC_WITH_AC4_AJOC
    if ((argc == 3 || argc == 4) && std::wstring_view(argv[1]) == L"--ajoc") {
        compare_ajoc(argv[2], {});
        if (argc == 4) compare_ajoc(argv[2], argv[3]);
        return 0;
    }
#endif
    if (argc == 2 && fs::is_directory(argv[1])) {
        synthetic(argv[1]);
    } else {
        require(argc == 2 || argc == 3, "usage: ac4_input_test FILE [HEADPHONE_MODEL]");
        compare(argv[1], {});
        if (argc == 3) compare(argv[1], argv[2]);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
