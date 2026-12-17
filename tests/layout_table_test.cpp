// Pin the Preferences order and the actual interleaved channels delivered by
// the renderer. These expectations are independent of its runtime layout API.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/joc_decode.h"
#include "../src/playback_stream.h"

namespace {

int g_failures = 0;

void check(bool condition, const char* what, const std::string& detail) {
    if (condition) return;
    ++g_failures;
    std::printf("FAIL %s: %s\n", what, detail.c_str());
}

// What the reference renderer emits for each layout, as a space-separated list:
// the names in the order the renderer writes its channels.  The PCM handed to the
// host is that order unchanged (the chunk map is the host default for the count).
struct Expected {
    const char* name;
    const char* order;
};

const Expected kExpected[] = {
    {"2.0", "L R"},
    {"3.1", "L R C LFE"},
    {"4.0", "L R Lrs Rrs"},
    {"5.1", "L R C LFE Ls Rs"},
    {"7.1", "L R C LFE Lrs Rrs Ls Rs"},
    {"5.1.2", "L R C LFE Ls Rs Ltm Rtm"},
    {"5.1.4", "L R C LFE Ls Rs Ltf Rtf Ltr Rtr"},
    {"7.1.2", "L R C LFE Lrs Rrs Ls Rs Ltm Rtm"},
    {"7.1.4", "L R C LFE Lrs Rrs Ls Rs Ltf Rtf Ltr Rtr"},
    {"9.1.4", "L R C LFE Lrs Rrs Ls Rs Ltf Rtf Ltr Rtr Lw Rw"},
    {"9.1.6", "L R C LFE Lrs Rrs Ls Rs Ltf Rtf Ltr Rtr Ltm Rtm Lw Rw"},
    {"6.0", "L R Ls Rs Lrs Rrs"},
};

std::string join(const std::vector<std::string>& words) {
    std::string text;
    for (const std::string& word : words) {
        if (!text.empty()) text += ' ';
        text += word;
    }
    return text;
}

void check_layout(const Expected& expected) {
    const std::string name = expected.name;
    const joc_decode::LayoutSpec* spec = nullptr;
    std::size_t count = 0;
    const joc_decode::LayoutSpec* table = joc_decode::layout_table(&count);
    for (std::size_t i = 0; i < count; ++i) {
        if (name == table[i].name) spec = &table[i];
    }
    check(spec != nullptr, "layout is in the table", name);
    if (spec == nullptr) return;

    check(spec->channels == joc_decode::speaker_channels(name),
          "channel count matches speaker_channels()", name);
    check(spec->channels <= joc_decode::kMaxLayoutChannels, "channel count fits the table",
          name);

    check(spec->channels && spec->speakers, "renderer accepts the layout", name);
    if (!spec->speakers) return;
    std::vector<std::string> channels;
    for (unsigned i = 0; i < spec->channels; ++i) {
        check(spec->speakers[i] != nullptr && spec->speakers[i][0] != '\0',
              "channel has a name", name + " channel " + std::to_string(i));
        channels.push_back(spec->speakers[i] != nullptr ? spec->speakers[i] : "");
    }
    check(join(channels) == expected.order, "channel order", name + " got " + join(channels));

    // Exercise the same stream adapter as the component. Speakers work even
    // when the configured model cannot be read. PCM takeover needs that model.
    using Stream = joc_decode::PlaybackStream;
    joc_decode::Settings settings;
    settings.output = joc_decode::Output::kSpeaker;
    settings.speaker_layout = name;
    settings.hrtf_file = ".";
    Stream stream;
    std::string error;
    check(stream.open(Stream::Input::kJoc, settings, &error), "open speaker stream", name);
    check(stream.channels() == spec->channels, "stream channel count", name);
    check(stream.reset(&error), "reset speaker stream", name);
    check(!stream.open(Stream::Input::kPcmLayout, settings, &error) && !error.empty(),
          "PCM takeover requires a headphone model", name);
    check(!stream.is_open() && stream.channels() == 0, "failed reopen releases stream", name);
}

}  // namespace

int main() {
    std::size_t count = 0;
    const joc_decode::LayoutSpec* table = joc_decode::layout_table(&count);
    const std::size_t expected_count = sizeof(kExpected) / sizeof(kExpected[0]);
    check(count == expected_count, "layout count matches the expected list",
          std::to_string(count) + " vs " + std::to_string(expected_count));
    for (std::size_t i = 0; i < count && i < expected_count; ++i) {
        check(std::strcmp(table[i].name, kExpected[i].name) == 0, "layout order",
              std::string(table[i].name) + " vs " + kExpected[i].name);
    }

    for (const Expected& expected : kExpected) check_layout(expected);

    for (const char* rejected : {"3.0", "5.0", "6.1", "7.0", "22.2", "4.0 Surround",
                                 "4.0 Quad", ""}) {
        check(joc_decode::speaker_channels(rejected) == 0, "unsupported layout rejected",
              rejected);
    }

    if (g_failures == 0) {
        std::printf("layout_table_test: %zu layouts, 0 problem(s)\n", count);
        return 0;
    }
    std::printf("layout_table_test: %d problem(s)\n", g_failures);
    return 1;
}
