// The umbrella must come first: cfg_var.h pulls in cfg_var_legacy.h, whose whole
// body is behind FOOBAR2000_HAVE_CFG_VAR_LEGACY, a macro foobar2000-winver.h sets.
#include <SDK/foobar2000-lite.h>

#include <SDK/cfg_var.h>

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "log.h"
#include "settings.h"

namespace {

// One GUID per stored value.  These are the on-disk identity of a setting and
// must never be reused for a different meaning.
constexpr GUID kGuidOutput = {0x2f1c4a90, 0x6d3e, 0x4b51, {0x9a, 0x77, 0x0c, 0x31, 0x8d, 0x54, 0x2e, 0x10}};
constexpr GUID kGuidLayout = {0x7b62e5d1, 0x14a8, 0x4c07, {0x83, 0x2f, 0x6b, 0x90, 0x5a, 0x1d, 0xc4, 0x72}};
// Keep the existing path key when upgrading the renderer.
constexpr GUID kGuidHrtfFile = {0x4e8a1f36, 0x2c95, 0x47d0, {0xb1, 0x68, 0x3e, 0xa2, 0x77, 0x09, 0xf5, 0x8c}};
constexpr GUID kGuidBinauralMode = {0x1a57c9e4, 0x83b6, 0x42f1, {0x9c, 0x50, 0x24, 0xfd, 0x6a, 0x18, 0x73, 0x0e}};
constexpr GUID kGuidForceAjocBinauralMode = {0xae543d7b, 0xd94a, 0x4bd8, {0xbc, 0x2d, 0x0f, 0x72, 0x86, 0x12, 0x6c, 0xd9}};
constexpr GUID kGuidGainEnabled = {0x74b1e5c8, 0x2a39, 0x4d16, {0x8f, 0x62, 0x0d, 0x51, 0xb7, 0x3c, 0x9a, 0x28}};
constexpr GUID kGuidGain = {0x6c04d8b2, 0xe75f, 0x4a39, {0x8d, 0x26, 0x51, 0xb3, 0xc8, 0x40, 0x9e, 0x27}};
constexpr GUID kGuidTail = {0x38f1b6a7, 0x0d24, 0x4e88, {0xb7, 0x95, 0x2c, 0x61, 0x4f, 0xd2, 0x08, 0xa3}};
constexpr GUID kGuidForceInt24 = {0xd2c67f41, 0x8b53, 0x4a2e, {0x97, 0x61, 0x0f, 0xc8, 0x35, 0xba, 0x64, 0x12}};
constexpr GUID kGuidSwapSideRear = {0x2b7f6d18, 0x59c4, 0x4a83, {0x8e, 0x15, 0x73, 0xac, 0x06, 0xd9, 0x4b, 0x27}};
constexpr GUID kGuidDialnorm = {0x47e2a9b3, 0x6c14, 0x4d78, {0x81, 0x5f, 0x2a, 0xc7, 0x90, 0x3e, 0x64, 0xb1}};
constexpr GUID kGuidTakeOverPcm = {0x9f2b6c41, 0x7d38, 0x4a05, {0x86, 0x1e, 0x52, 0xb9, 0x0c, 0x74, 0xe3, 0x28}};
constexpr GUID kGuidObjectDelay = {0x5b2e9c18, 0xa640, 0x4d7b, {0x92, 0x0e, 0x37, 0xc5, 0x81, 0x6b, 0x2a, 0x54}};
constexpr GUID kGuidThreads = {0xcb7a4015, 0x3f98, 0x4c62, {0xa0, 0x8d, 0x1b, 0x74, 0x29, 0xe6, 0x53, 0x0f}};
constexpr GUID kGuidFfmpeg = {0x0e9d37c2, 0x5a18, 0x4b40, {0xb6, 0x3f, 0x88, 0x2d, 0x9a, 0x70, 0x1c, 0x65}};
constexpr GUID kGuidLanguage = {0x58e17a04, 0x3d92, 0x4f6b, {0xa1, 0x27, 0x94, 0xc8, 0x0b, 0x6d, 0x53, 0xe1}};
cfg_uint g_output(kGuidOutput, 0);
cfg_string g_layout(kGuidLayout, "7.1");
cfg_string g_hrtf_file(kGuidHrtfFile, "");
cfg_uint g_binaural_mode(kGuidBinauralMode, 3);
cfg_bool g_force_ajoc_binaural_mode(kGuidForceAjocBinauralMode, false);
cfg_bool g_gain_enabled(kGuidGainEnabled, true);
// milli-decibels, so the value stays an integer
cfg_int g_gain_mdb(kGuidGain, 0);
// milli-seconds
cfg_uint g_tail_ms(kGuidTail, 5000);
// Deliver int24 instead of float32.
cfg_bool g_force_int24(kGuidForceInt24, false);
// Swap the side and rear surround pairs in the delivered PCM.
cfg_bool g_swap_side_rear(kGuidSwapSideRear, false);
cfg_bool g_take_over_pcm(kGuidTakeOverPcm, false);
cfg_bool g_dialnorm(kGuidDialnorm, false);
cfg_uint g_object_delay(kGuidObjectDelay, 1473);
cfg_uint g_threads(kGuidThreads, 0);
cfg_string g_ffmpeg(kGuidFfmpeg, "ffmpeg");
// 0 = follow the Windows user-interface language, 1 = Chinese, 2 = English.
cfg_uint g_language(kGuidLanguage, 0);

// Appends an optional trailing field to one of the fixed describe() buffers, so a
// setting that is off leaves the line exactly as it was.
template <std::size_t N>
void append_to(char (&buffer)[N], const char* text) {
    if (text == nullptr || *text == '\0') return;
    const std::size_t used = std::strlen(buffer);
    const std::size_t extra = std::strlen(text);
    if (used + extra + 1u > N) return;
    std::memcpy(buffer + used, text, extra + 1u);
}

std::string environment(const char* name) {
    char buffer[4096] = {};
    const DWORD length = GetEnvironmentVariableA(name, buffer, sizeof(buffer));
    if (length == 0 || length >= sizeof(buffer)) return {};
    return std::string(buffer, length);
}

bool env_double(const char* name, double* out) {
    const std::string text = environment(name);
    if (text.empty()) return false;
    *out = std::atof(text.c_str());
    joc_log::line("settings: %s overrides the stored value (%.3f)", name, *out);
    return true;
}

bool env_uint(const char* name, unsigned* out) {
    const std::string text = environment(name);
    if (text.empty()) return false;
    *out = static_cast<unsigned>(std::strtoul(text.c_str(), nullptr, 10));
    joc_log::line("settings: %s overrides the stored value (%u)", name, *out);
    return true;
}

bool env_string(const char* name, std::string* out) {
    const std::string text = environment(name);
    if (text.empty()) return false;
    *out = text;
    joc_log::line("settings: %s overrides the stored value (%s)", name, text.c_str());
    return true;
}

}  // namespace

namespace joc_settings {

const char* hrtf_default_file_name() { return "binaural.personalized_headphone"; }

Values defaults() { return Values(); }

Values read() {
    Values values;
    values.output = static_cast<int>(static_cast<unsigned>(g_output));
    values.speaker_layout = g_layout.get_ptr();
    // A layout the core does not accept (an old build offered several it never
    // accepted) would fail when the renderer is created, and the page cannot show it
    // either, because its list is the core's own table.  Falling back here makes the
    // stored value usable again and the page show what will actually be rendered.
    if (joc_decode::speaker_channels(values.speaker_layout) == 0) {
        static std::atomic<bool> warned{false};
        if (!warned.exchange(true, std::memory_order_relaxed)) {
            joc_log::line("settings: stored speaker layout \"%s\" is not one the core "
                          "accepts; using 7.1",
                          values.speaker_layout.c_str());
        }
        values.speaker_layout = "7.1";
    }
    values.hrtf_file = g_hrtf_file.get_ptr();
    values.binaural_mode = static_cast<unsigned>(g_binaural_mode);
    values.force_ajoc_binaural_mode = static_cast<bool>(g_force_ajoc_binaural_mode);
    values.gain_enabled = static_cast<bool>(g_gain_enabled);
    values.gain_db = static_cast<double>(static_cast<long long>(g_gain_mdb)) / 1000.0;
    values.tail_seconds = static_cast<double>(static_cast<unsigned>(g_tail_ms)) / 1000.0;
    values.force_int24 = static_cast<bool>(g_force_int24);
    values.swap_side_rear = static_cast<bool>(g_swap_side_rear);
    values.take_over_pcm = static_cast<bool>(g_take_over_pcm);
    values.dialnorm = static_cast<bool>(g_dialnorm);
    values.object_delay_samples = static_cast<unsigned>(g_object_delay);
    values.native_threads = static_cast<unsigned>(g_threads);
    values.ffmpeg_path = g_ffmpeg.get_ptr();
    if (values.ffmpeg_path.empty()) values.ffmpeg_path = "ffmpeg";
    const unsigned language = static_cast<unsigned>(g_language);
    values.language = language <= 2u ? static_cast<joc_lang::Language>(language)
                                     : joc_lang::Language::kSystem;
    // The page and the messages both read this far, so the development override
    // lives here rather than in current(), where only the decoder would see it.
    std::string text;
    if (env_string("JOC_LANGUAGE", &text)) {
        values.language = (text == "en" || text == "english")
                              ? joc_lang::Language::kEnglish
                              : (text == "zh" || text == "chinese")
                                    ? joc_lang::Language::kChineseSimplified
                                    : joc_lang::Language::kSystem;
    }
    return values;
}

void write(const Values& values) {
    g_output = static_cast<unsigned>(values.output);
    g_layout = values.speaker_layout.c_str();
    g_hrtf_file = values.hrtf_file.c_str();
    g_binaural_mode = values.binaural_mode;
    g_force_ajoc_binaural_mode = values.force_ajoc_binaural_mode;
    g_gain_enabled = values.gain_enabled;
    g_gain_mdb = static_cast<long long>(values.gain_db * 1000.0 + (values.gain_db >= 0 ? 0.5 : -0.5));
    g_tail_ms = static_cast<unsigned>(values.tail_seconds * 1000.0 + 0.5);
    g_force_int24 = values.force_int24;
    g_swap_side_rear = values.swap_side_rear;
    g_take_over_pcm = values.take_over_pcm;
    g_dialnorm = values.dialnorm;
    g_object_delay = values.object_delay_samples;
    g_threads = values.native_threads;
    g_ffmpeg = values.ffmpeg_path.c_str();
    g_language = static_cast<unsigned>(values.language);
}

joc_decode::Settings current() {
    Values values = read();

    std::string text;
    if (env_string("JOC_OUTPUT", &text)) values.output = (text == "speaker") ? 1 : 0;
    if (env_string("JOC_LAYOUT", &text)) values.speaker_layout = text;
    (void)env_string("JOC_HRTF", &values.hrtf_file);
    (void)env_string("JOC_FFMPEG", &values.ffmpeg_path);
    if (env_string("JOC_BINAURAL_MODE", &text)) {
        values.binaural_mode = (text == "near") ? 1u : (text == "far") ? 2u : 3u;
    }
    if (env_string("JOC_FORCE_AJOC_BINAURAL_MODE", &text))
        values.force_ajoc_binaural_mode = (text != "0");
    (void)env_double("JOC_GAIN_DB", &values.gain_db);
    if (env_string("JOC_GAIN_ENABLED", &text)) values.gain_enabled = (text != "0");
    (void)env_double("JOC_TAIL_SECONDS", &values.tail_seconds);
    if (env_string("JOC_FORCE_INT24", &text)) values.force_int24 = (text != "0");
    if (env_string("JOC_SWAP_SIDE_REAR", &text)) values.swap_side_rear = (text != "0");
    if (env_string("JOC_TAKE_OVER_PCM", &text)) values.take_over_pcm = (text != "0");
    if (env_string("JOC_DIALNORM", &text)) values.dialnorm = (text != "0");
    (void)env_uint("JOC_OBJECT_DELAY", &values.object_delay_samples);
    (void)env_uint("JOC_THREADS", &values.native_threads);

    joc_decode::Settings settings;
    settings.output =
        (values.output == 0) ? joc_decode::Output::kBinaural : joc_decode::Output::kSpeaker;
    settings.speaker_layout = values.speaker_layout;
    settings.hrtf_file = values.hrtf_file;
    settings.binaural_mode = values.binaural_mode;
    settings.force_ajoc_binaural_mode = values.force_ajoc_binaural_mode;
    // The switch is explicit rather than implied by the value: binaural rendering
    // can exceed full scale on material that does not clip in the core mix, so
    // attenuation has to be visible and switchable.
    settings.gain_db = values.gain_enabled ? values.gain_db : 0.0;
    settings.tail_seconds = values.tail_seconds;
    settings.force_int24 = values.force_int24;
    settings.swap_side_rear = values.swap_side_rear;
    settings.take_over_pcm = values.take_over_pcm;
    settings.dialnorm = values.dialnorm;
    settings.object_delay_samples = values.object_delay_samples;
    settings.native_threads = values.native_threads;
    settings.ffmpeg_path = values.ffmpeg_path.empty() ? "ffmpeg" : values.ffmpeg_path;
    return settings;
}

const char* binaural_mode_name(unsigned mode) {
    switch (mode) {
        case 1: return "near";
        case 2: return "far";
        default: return "mid";
    }
}

std::string describe(const joc_decode::Settings& settings) {
    char text[640] = {};
    if (settings.output == joc_decode::Output::kBinaural) {
        std::snprintf(text, sizeof(text),
                      "binaural, hrtf=%s, mode=%u, gain=%.2f dB, tail=%.2f s, delay=%u, "
                      "threads=%u",
                      settings.hrtf_file.empty() ? "(默认位置)" : settings.hrtf_file.c_str(),
                      settings.binaural_mode, settings.gain_db, settings.tail_seconds,
                      settings.object_delay_samples, settings.native_threads);
    } else {
        // The HRTF fields mean nothing here, and printing them only invites the
        // reader to wonder why one is missing.
        std::snprintf(text, sizeof(text),
                      "speaker %s, gain=%.2f dB, delay=%u, threads=%u",
                      settings.speaker_layout.c_str(), settings.gain_db,
                      settings.object_delay_samples, settings.native_threads);
    }
    // Stated only when it is not the default, so a default log line reads as it
    // always did.
    append_to(text, settings.force_int24 ? ", int24=forced" : "");
    append_to(text, settings.swap_side_rear ? ", swap=side/rear" : "");
    return text;
}

std::string describe(const Values& values) {
    char text[640] = {};
    std::snprintf(text, sizeof(text),
                  "output=%d layout=%s hrtf=%s mode=%u gain=%s%.2f dB tail=%.2f s delay=%u "
                  "threads=%u pcm_takeover=%s pcm_ffmpeg=\"%s\"",
                  values.output, values.speaker_layout.c_str(), values.hrtf_file.c_str(),
                  values.binaural_mode, values.gain_enabled ? "" : "(off) ", values.gain_db,
                  values.tail_seconds, values.object_delay_samples, values.native_threads,
                  values.take_over_pcm ? "on" : "off", values.ffmpeg_path.c_str());
    append_to(text, values.force_int24 ? " int24=forced" : "");
    append_to(text, values.force_ajoc_binaural_mode ? " ajoc_mode=forced" : "");
    append_to(text, values.swap_side_rear ? " swap=side/rear" : "");
    append_to(text, values.language == joc_lang::Language::kSystem
                        ? " language=system"
                        : (values.language == joc_lang::Language::kEnglish
                               ? " language=english"
                               : " language=chinese"));
    return text;
}

}  // namespace joc_settings
