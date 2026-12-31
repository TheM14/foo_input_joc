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

void synthetic(const fs::path& dir) {
    const auto phones = dir / "synthetic.personalized_headphone";
    const auto raw = dir / "synthetic.ac4";
    const auto mov = dir / "fragment.mov";
    const auto edit = dir / "edit.m4a";
    compare(raw, {});
    compare(raw, phones, -6.25);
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
