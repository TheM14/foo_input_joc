// See lang.h: one row per string, Chinese first because it is the source text.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "lang.h"

namespace joc_lang {

namespace {

struct Entry {
    Text id;
    const char* zh;
    const char* en;
};

constexpr Entry kTexts[] = {
    {Text::kPageName, "JOC + AC-4 解码器", "JOC + AC-4 decoder"},
    {Text::kGroupOutput, "输出", "Output"},
    {Text::kRadioBinaural, "双耳（HRTF）", "Binaural (HRTF)"},
    {Text::kRadioSpeaker, "扬声器布局", "Speaker layout"},
    {Text::kCheckAjocForceMode, "强制 A-JOC 使用所选双耳模式", "Force selected binaural mode for A-JOC"},
    {Text::kLabelMode, "双耳模式", "Binaural mode"},
    {Text::kComboModeNear, "near（近场）", "near"},
    {Text::kComboModeMid, "mid（默认）", "mid (default)"},
    {Text::kComboModeFar, "far（远场）", "far"},
    {Text::kLabelTail, "房间尾音（秒）", "Room tail (s)"},
    {Text::kCheckInt24, "强制 24bit 输出（int24）", "Force 24-bit output (int24)"},
    {Text::kCheckPcm, "接管普通 PCM 源（ffmpeg 解码）", "Take over PCM sources (FFmpeg)"},
    {Text::kSpeakerStatus, "扬声器布局 %s", "Speaker layout %s"},
    {Text::kAjocMetadataStatus, "A-JOC 优先使用音轨指定的双耳模式，未指定的对象使用 %s。",
     "A-JOC uses %s until each object specifies its own mode."},
    {Text::kAjocForcedStatus, "A-JOC 所有对象都使用 %s，包括标记为 Off 的对象。",
     "A-JOC uses %s for all objects, including those set to Off."},
    {Text::kGroupHrtf, "HRTF", "HRTF"},
    {Text::kRadioRosella, "Rosella 个性化模型", "Rosella personalized model"},
    {Text::kLabelHrtfFile, "HRTF 文件", "HRTF file"},
    {Text::kButtonBrowse, "浏览…", "Browse…"},
    {Text::kHrtfHint,
     "留空时查找 HRTF\\binaural.personalized_headphone。缺少默认模型时 IMS 播放立体声。",
     "HRTF\\binaural.personalized_headphone is the default. IMS falls back to stereo."},
    {Text::kHrtfSourceRosella, "Rosella 个性化模型", "Rosella personalized model"},
    {Text::kHrtfDefault, "默认", "default"},
    {Text::kHrtfDefaultUnknown, "无法确定默认路径",
     "cannot resolve the default location"},
    {Text::kGroupGain, "增益 / 响度", "Gain / loudness"},
    {Text::kCheckGain, "应用增益", "Apply gain"},
    {Text::kCheckDialnorm, "Dolby Dialnorm 响度均衡（-31 dBFS）",
     "Dolby Dialnorm loudness (-31 dBFS)"},
    {Text::kLabelGainUnit, "dB", "dB"},
    {Text::kGainStatusOn, "增益开 %.2f dB", "gain on, %.2f dB"},
    {Text::kGainStatusOff, "增益关（输出不衰减）", "gain off (no attenuation)"},
    {Text::kCheckSwapSideRear, "交换侧环绕与后环绕声道",
     "Swap side and rear channels"},
    {Text::kGroupOther, "其它", "Other"},
    {Text::kLabelLanguage, "界面语言", "Language"},
    {Text::kLabelFfmpeg, "FFmpeg (PCM)", "FFmpeg (PCM)"},
    {Text::kLanguageSystem, "跟随系统", "Follow system"},
    {Text::kLanguageChinese, "简体中文", "简体中文"},
    {Text::kLanguageEnglish, "English", "English"},
    {Text::kSeparator, "：", ": "},
    {Text::kErrorFfmpeg,
     "普通 PCM 接管无法启动 FFmpeg，请检查 Preferences → Tools → JOC + AC-4 解码器中的 "
     "FFmpeg (PCM) 路径。播放 JOC 和 AC-4 无需 FFmpeg。",
     "PCM takeover could not start FFmpeg. Check the FFmpeg (PCM) path in "
     "Preferences → Tools → JOC + AC-4 decoder. JOC and AC-4 play without FFmpeg."},
    {Text::kErrorHrtfNeeded,
     "双耳渲染需要 HRTF 数据文件，请在 Preferences → Tools → JOC + AC-4 解码器中指定，"
     "或把输出改为扬声器布局。",
     "Binaural rendering needs an HRTF data file. Set one in Preferences → "
     "Tools → JOC + AC-4 decoder, or switch the output to a speaker layout."},
    {Text::kErrorRenderStream, "无法创建渲染流。", "Cannot create the render stream."},
    {Text::kErrorSeek, "无法跳转到目标位置。", "Cannot seek to the target position."},
};

}  // namespace

Language resolve(Language language) {
    if (language == Language::kChineseSimplified || language == Language::kEnglish) {
        return language;
    }
    // PRIMARYLANGID stays the same across the Chinese variants, so a Traditional
    // Chinese Windows reads the simplified column rather than English.
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE
               ? Language::kChineseSimplified
               : Language::kEnglish;
}

const char* get(Language language, Text id) {
    const bool english = resolve(language) == Language::kEnglish;
    for (const Entry& entry : kTexts) {
        if (entry.id == id) return english ? entry.en : entry.zh;
    }
    return "";
}

}  // namespace joc_lang
