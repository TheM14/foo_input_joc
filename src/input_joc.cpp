// The foobar2000 input component: E-AC-3 JOC and AC-4 files.
//
// One deliberate behaviour dominates this file: open() decides from the bitstream
// whether the file is supported, and throws exception_io_unsupported_format when
// it is not. A plain E-AC-3 file must be handed back to the decoder the user
// already had, so that installing this component cannot change how ordinary
// Dolby Digital Plus files sound.

#include <SDK/foobar2000-lite.h>

#include <SDK/audio_chunk.h>
#include <SDK/console.h>
#include <SDK/exception_io.h>
#include <SDK/file_info.h>
#include <SDK/file_info_impl.h>
#include <SDK/input.h>
#include <SDK/input_file_type.h>
#include <SDK/input_impl.h>
#include <SDK/tag_processor.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "ac4_input.h"
#include "container_scan.h"
#include "joc_decode.h"
#include "log.h"
#include "pcm_source.h"
#include "prefs.h"
#include "settings.h"

namespace {

constexpr std::size_t kRunFrames = 4096u;
constexpr unsigned kSampleRate = 48000;
static_assert(kSampleRate == ac4ims::sample_rate && kRunFrames >= ac4ims::frame_size);

// Formats the PCM takeover owns.  Containers are deliberately absent: MP4/M4A
// may carry a JOC or AC-4 track, so those still go through the native probe first.
bool is_pcm_takeover_extension(const char* extension) {
    static const char* const kExtensions[] = {
        // Dekophony maps decoded PCM in 2.0/5.1/7.1.  TrueHD/MLP is
        // included too, but an Atmos TrueHD stream loses its objects when ffmpeg
        // decodes it to PCM.  DSD (DSF/DFF) is deliberately absent.
        "wav", "flac", "mp3", "aac", "ogg", "opus", "wma", "aif", "aiff",
        "ac3", "dts", "dtshd", "dtsma", "wv", "ape", "tta", "mpc", "au",
        "snd", "caf", "thd", "mlp", "truehd"};
    for (const char* candidate : kExtensions) {
        if (extension != nullptr && stricmp_utf8(extension, candidate) == 0) return true;
    }
    return false;
}

// Largest magnitude in a block, for the delivery check in decode_run().
template <typename Sample>
double peak_of(const Sample* values, std::size_t count) {
    double peak = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        const double value =
            values[i] < Sample(0) ? -static_cast<double>(values[i]) : static_cast<double>(values[i]);
        if (value > peak) peak = value;
    }
    return peak;
}

// Identity in the decoder priority table.

const GUID g_decoder_guid = {0x9c3f1d58, 0x27ab, 0x4e64, {0xb0, 0x93, 0x5e, 0x1c, 0xd7, 0x48, 0x2f, 0xa6}};

const char* output_name(const joc_decode::Settings& settings) {
    return (settings.output == joc_decode::Output::kBinaural) ? "binaural (HRTF)" : "speaker";
}

std::string binaural_render_name(const joc_decode::Settings& settings, bool ajoc) {
    std::string name = "binaural (";
    if (ajoc) name += settings.force_ajoc_binaural_mode ? "forced " : "metadata, fallback ";
    return name + joc_settings::binaural_mode_name(settings.binaural_mode) + ")";
}

std::string file_name_of(const std::string& path) {
    const std::string::size_type slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// A library scan opens every container in the library through open(), and all but
// a few of them are declined because their audio is not E-AC-3 JOC.  The per-file
// lines are what makes a scan diagnosable -- "the file that should have been
// claimed was not, and here is why" -- but a large library is hundreds of
// thousands of them, so a running summary is logged as well.  It is short enough
// to survive the log rolling over, which is what a scan of that size makes it do.
constexpr unsigned kDeclineSummaryEvery = 1000;
std::atomic<unsigned> g_declined{0};
std::atomic<unsigned> g_claimed{0};

// One place for "this file is not ours".  The message stays the caller's, so a
// decline that failed rather than decided still reads as one.
void decline(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    joc_log::line_v(fmt, args);
    va_end(args);

    const unsigned count = g_declined.fetch_add(1, std::memory_order_relaxed) + 1;
    if ((count % kDeclineSummaryEvery) == 0u) {
        joc_log::line("scan: %u file(s) declined, %u claimed so far", count,
                      g_claimed.load(std::memory_order_relaxed));
    }
}

// ---------------------------------------------------------------------------
// Tags of a file this component has taken over.
//
// An MP4/M4A keeps its tags in its own metadata box, and the component that knows
// how to read and write them is the container reader the core already ships.
// Claiming a file for decoding must not take it away from that reader, and the SDK
// has no "decode with me, ask someone else for tags" arrangement -- whichever
// entry answers open() answers for everything.  So the information read and write
// paths are forwarded to whichever other entry claims the file, and only the tags
// of its answer are merged into ours: the technical information stays this
// component's own, which is what tells a user the file is JOC rather than plain
// E-AC-3.
// ---------------------------------------------------------------------------

// Entries other than this one that claim the path, in the user's own decoding
// order.  Ourselves is never in the list: an open forwarded back here would enter
// open() again, for ever.
void forwarding_candidates(const char* url, pfc::list_t<input_entry::ptr>& out) {
    out.remove_all();
    input_manager_v3::ptr manager;
    if (input_manager_v3::tryGet(manager)) {
        manager->get_enabled_inputs(out);
    } else {
        input_entry::g_find_inputs_by_path_ex(out, url,
                                              [](input_entry::ptr) { return true; });
    }
    const char* dot = std::strrchr(url, '.');
    const char* extension = (dot != nullptr) ? dot + 1 : "";
    const GUID self = g_decoder_guid;
    for (t_size index = out.get_count(); index-- > 0;) {
        input_entry::ptr entry = out[index];
        if (entry->get_guid_() == self || !entry->is_our_path(url, extension)) {
            out.remove_by_idx(index);
        }
    }
}

// Opens the file again through another entry, for information reading or writing.
// The file is left unopened on our side, so the other entry can have it to itself.
template <typename t_interface>
bool open_forwarded(service_ptr_t<t_interface>& out, const GUID& what_for, const char* url,
                    abort_callback& abort, pfc::string8* name) {
    out.release();
    pfc::list_t<input_entry::ptr> candidates;
    forwarding_candidates(url, candidates);
    if (candidates.get_count() == 0) return false;
    try {
        GUID used = pfc::guid_null;
        service_ptr opened = input_entry::g_open_from_list(candidates, what_for, nullptr, url,
                                                           nullptr, abort, &used);
        if (!opened.is_valid() || !opened->service_query_t(out)) return false;
        if (name != nullptr) {
            input_entry::ptr entry = input_entry::g_find_by_guid(used);
            *name = entry.is_valid() ? entry->get_name_() : "another component";
        }
        return true;
    } catch (const pfc::exception& error) {
        joc_log::line("decoder: no other component answers for this file's tags: %s",
                      error.what());
        return false;
    }
}

// Bytes in front of the E-AC-3 stream, which is where a tagging tool puts an
// ID3v2 tag.  The renderer refuses a stream that does not begin on a syncword and
// never resynchronises, so the walk and the feed both have to start after it.
t_filesize leading_tag_bytes(file::ptr const& source, abort_callback& abort) {
    if (!source.is_valid()) return 0;
    try {
        if (source->get_position(abort) != 0) source->seek(0, abort);
        return tag_processor::skip_id3v2(source, abort);
    } catch (const pfc::exception& error) {
        joc_log::line("decoder: cannot inspect the area in front of the stream: %s",
                      error.what());
        return 0;
    }
}

// Tags read straight from the file, for a bare stream that no other component
// claims: an ID3v2 tag in front of the syncframes, or an APEv2/ID3v1 tag behind
// them.  Neither is part of E-AC-3, so a tag that is there was written by a
// tagging tool and is worth showing.
void read_local_tags(file::ptr const& source, file_info& info, abort_callback& abort) {
    if (!source.is_valid()) return;
    bool found = false;
    try {
        source->seek(0, abort);
        tag_processor::read_id3v2(source, info, abort);
        found = true;
    } catch (const pfc::exception&) {
        // No leading tag; the trailing one is still worth a look.
    }
    try {
        tag_processor::read_trailing(source, info, abort);
        found = true;
    } catch (const pfc::exception&) {
    }
    if (found) {
        joc_log::line("decoder: %u tag field(s) read from the file itself",
                      static_cast<unsigned>(info.meta_get_count()));
    }
}

// The chunk channel map handed to the host while playing.  A map of zero (the
// SDK's "unspecified") is accepted by audio_chunk but rejected further down the
// output chain ("invalid audio stream specification"), and no WAVE map describes
// the renderer's order for the wider layouts, so the chunks carry the map the
// host itself uses for that channel count: it only transports the channel count
// and makes no claim about Dolby positions.  The file properties stay unspecified
// (see get_info), so nothing downstream is told a position this layout does not
// have; the PCM keeps the layout table's order either way.
unsigned channel_map_for(unsigned channels) {
    return audio_chunk::g_guess_channel_config(channels);
}

std::string mask_text(unsigned mask) {
    char text[16] = {};
    std::snprintf(text, sizeof(text), "0x%X", mask);
    return text;
}

class input_joc : public input_stubs {
public:
    void open(service_ptr_t<file> hint, const char* path, t_input_open_reason reason,
              abort_callback& abort) {
        m_path = (path != nullptr) ? path : "";

        if (reason == input_open_info_write) {
            // Forward tag writes to the component that owns the format. The file is
            // left unopened here, because a write-mode handle of ours would make
            // the writer that replaces it fail on a sharing violation.
            m_write_only = true;
            if (!open_forwarded(m_forward_writer, input_info_writer::class_guid, m_path.c_str(),
                                abort, &m_forward_name)) {
                throw exception_tagging_unsupported();
            }
            joc_log::line("decoder: open \"%s\" reason=2 tags: written by %s", m_path.c_str(),
                          m_forward_name.c_str());
            return;
        }

        service_ptr_t<file> source = hint;
        input_open_file_helper(source, path, reason, abort);
        m_file = source;

        // The core passes URLs ("file://C:\..."). The file APIs need a
        // native path, and a URL we cannot map to one is a file we cannot decode.
        try {
            m_native_path = filesystem::g_get_native_path(m_path.c_str());
        } catch (const pfc::exception& error) {
            decline("decoder: not a native file path (%s): %s", m_path.c_str(), error.what());
            throw exception_io_unsupported_format();
        }

        const char* extension = std::strrchr(m_native_path.get_ptr(), '.');
        extension = (extension != nullptr) ? extension + 1 : "";

        const joc_decode::Settings current = joc_settings::current();
        joc_log::line("decoder: PCM takeover=%s, extension=%s",
                      current.take_over_pcm ? "on" : "off",
                      extension != nullptr ? extension : "");
        if (current.take_over_pcm && is_pcm_takeover_extension(extension)) {
            open_pcm(current, abort);
            return;
        }

        if (stricmp_utf8(extension, "ac4") == 0) {
            open_ac4(abort);
        } else if (joc_container::is_container_extension(extension)) {
            open_container(extension, abort);
        } else {
            open_bare(abort);
        }
        if (m_pcm.is_open()) return;

        // Whatever else happens, the tags of this file are read by the component
        // that owns its format; failing to find one is not fatal, the technical
        // information below is still worth showing.
        if (!open_forwarded(m_forward_reader, input_info_reader::class_guid, m_path.c_str(), abort,
                            &m_forward_name)) {
            joc_log::line("decoder: no other component reads this file's tags");
        } else {
            joc_log::line("decoder: tags for \"%s\" are read by %s", m_path.c_str(),
                          m_forward_name.c_str());
        }
    }

    // A non-JOC E-AC-3 input (bare or in a container) can still be rendered:
    // ffmpeg decodes it to 48 kHz float32 and Dekophony's PCM_LAYOUT input maps
    // the channels.  JOC always wins; this only runs after the JOC probe said no.
    void open_pcm_fallback(abort_callback& abort, unsigned audio_index,
                           const char* reason) {
        joc_decode::Settings settings = joc_settings::current();
        if (!settings.take_over_pcm) {
            decline("decoder: yielding to the built-in decoder (%s)", reason);
            throw exception_io_unsupported_format();
        }
        joc_log::line("decoder: no JOC (%s); routing audio track %u through ffmpeg",
                      reason, audio_index);
        settings.audio_index = audio_index;
        settings.take_over_pcm = true;
        open_pcm(settings, abort);
    }

    // Ordinary PCM: ffmpeg is the only decoder.  Dekophony's PCM_LAYOUT stream
    // maps 2.0/5.1/7.1 to fixed objects and renders binaural; this component does
    // not hand the file to any other decoder.
    void open_pcm(const joc_decode::Settings& settings, abort_callback& abort) {
        std::string error;
        if (!m_pcm.open(m_native_path.get_ptr(), settings, &error)) {
            // A library scan can encounter thousands of files. Explain the
            // missing dependency once, then keep yielding to other decoders.
            static std::atomic_flag warned{};
            if (m_pcm.ffmpeg_launch_failed() && !warned.test_and_set()) {
                const auto language = joc_lang::resolve(joc_settings::read().language);
                console::print(joc_lang::get(language, joc_lang::Text::kErrorFfmpeg));
            }
            decline("decoder: PCM takeover could not decode the file (%s)", error.c_str());
            throw exception_io_unsupported_format();
        }
        m_pcm_initialized = false;
        m_length = m_pcm.length_seconds();
        m_channels = 2;
        m_channel_config = channel_map_for(m_channels);
        g_claimed.fetch_add(1, std::memory_order_relaxed);
        joc_log::line("decoder: claiming PCM source via ffmpeg (%.3f s, binaural)",
                      m_length);
        if (!open_forwarded(m_forward_reader, input_info_reader::class_guid,
                            m_path.c_str(), abort, &m_forward_name)) {
            joc_log::line("decoder: no other component reads this file's tags");
        }
    }

    void open_bare(abort_callback& abort) {
        m_stream_start = leading_tag_bytes(m_file, abort);
        if (m_stream_start != 0) {
            joc_log::line("decoder: %llu byte(s) of tags in front of the stream are skipped",
                          static_cast<unsigned long long>(m_stream_start));
        }

        // The native reader validates the final syncframe. Exclude APEv2 and
        // ID3v1 using the same SDK tag reader that supplies file properties.
        try {
            file_info_impl tags;
            const auto end = tag_processor::read_trailing_nothrow(m_file, tags, abort);
            if (end != filesize_invalid && end > m_stream_start) m_stream_end = end;
        } catch (const pfc::exception& error) {
            abort.check();
            joc_log::line("decoder: cannot inspect trailing tags: %s", error.what());
        }
        m_probe = joc_decode::probe_file(m_native_path.get_ptr(), 0, m_stream_start, m_stream_end,
                                         [&abort] { return !abort.is_aborting(); });
        abort.check();
        if (!m_probe.readable) {
            decline("decoder: cannot inspect audio stream (%s)", m_probe.detail.c_str());
            throw exception_io_unsupported_format();
        }
        if (!m_probe.joc) {
            open_pcm_fallback(abort, 0, m_probe.detail.c_str());
            return;
        }
        joc_log::line("decoder: claiming %s as E-AC-3 JOC (%s)", m_path.c_str(), m_probe.detail.c_str());
        g_claimed.fetch_add(1, std::memory_order_relaxed);
        m_input_kind = joc_decode::InputKind::kBare;
    }

    void open_ac4(abort_callback& abort) {
        abort.check();
        std::string error;
        const bool supported = m_ac4.probe(m_native_path.get_ptr(), &error);
        abort.check();
        if (!supported) {
            decline("decoder: unsupported AC-4 presentation (%s)", error.c_str());
            throw exception_io_unsupported_format();
        }
        m_length = m_ac4.duration();
        joc_log::line("decoder: claiming %s as AC-4 %s (%.6f s)", m_path.c_str(),
                      m_ac4.is_ajoc() ? "A-JOC" : "IMS", m_length);
        g_claimed.fetch_add(1, std::memory_order_relaxed);
    }

    // Check the container first, then validate only the selected presentation.
    void open_container(const char* extension, abort_callback& abort) {
        m_container = joc_container::scan(m_native_path.get_ptr());
        if (m_container.ac4) {
            m_input_kind = joc_decode::InputKind::kContainer;
            open_ac4(abort);
            return;
        }
        if (!m_container.eac3) {
            const joc_decode::Settings settings = joc_settings::current();
            if (settings.take_over_pcm) {
                open_pcm_fallback(abort, m_container.audio_index,
                                  m_container.detail.c_str());
                return;
            }
            decline("decoder: yielding to the built-in decoder (%s)",
                    m_container.detail.c_str());
            throw exception_io_unsupported_format();
        }

        bool joc = false;
        std::string detail;
        if (!joc_decode::probe_container_joc(m_native_path.get_ptr(), m_container.track_id,
                                            &joc, &detail, [&abort] { return !abort.is_aborting(); })) {
            abort.check();
            // An unreadable track may still contain JOC. Don't discard its
            // objects by silently treating a demux error as ordinary PCM.
            decline("decoder: cannot examine the E-AC-3 track (%s); yielding", detail.c_str());
            throw exception_io_unsupported_format();
        }
        if (!joc) {
            open_pcm_fallback(abort, m_container.audio_index, detail.c_str());
            return;
        }

        joc_log::line("decoder: claiming this file as E-AC-3 JOC (%s, audio track %u, .%s)",
                      joc_container::kind_name(m_container.kind), m_container.audio_index,
                      extension);
        g_claimed.fetch_add(1, std::memory_order_relaxed);
        m_input_kind = joc_decode::InputKind::kContainer;
    }

    void get_info(file_info& info, abort_callback& abort) {
        if (m_write_only) {
            // An instance opened to write tags is the writer's reader: what it
            // reports is exactly what the caller has just written.
            if (m_forward_writer.is_valid()) {
                m_forward_writer->get_info(0, info, abort);
                return;
            }
            throw exception_tagging_unsupported();
        }

        if (m_pcm.is_open()) {
            const joc_decode::Settings settings = joc_settings::current();
            info.info_set("codec", "PCM");
            info.info_set("codec_long", "PCM via ffmpeg (JOC binaural takeover)");
            info.info_set_int("samplerate", kSampleRate);
            info.info_set_channels_ex(2, channel_map_for(2));
            info.info_set_bitspersample(32u, true);
            info.set_length(m_length);
            info.info_set("joc_render", "binaural (PCM takeover)");
            info.info_set("joc_hrtf", settings.hrtf_file.empty()
                                          ? "(未设置)"
                                          : file_name_of(settings.hrtf_file).c_str());
            if (m_forward_reader.is_valid()) {
                try {
                    file_info_impl tags;
                    m_forward_reader->get_info(0, tags, abort);
                    info.copy_meta(tags);
                } catch (const pfc::exception& error) {
                    joc_log::line("decoder: reading this file's own tags failed: %s",
                                  error.what());
                }
            }
            joc_log::line("decoder: get_info PCM takeover duration=%.3f s", m_length);
            return;
        }

        const bool container = (m_input_kind == joc_decode::InputKind::kContainer);
        const bool ac4 = m_ac4.is_open();
        const bool ims = ac4 && !m_ac4.is_ajoc();
        const auto& probe = m_probe;
        const joc_decode::Settings settings = joc_settings::current();

        // A container knows its own duration even though the E-AC-3 syncframes are
        // not directly addressable in the file.
        double duration = probe.duration_seconds;
        if (container && m_container.duration_seconds > 0.0) duration = m_container.duration_seconds;
        // Both AC-4 backends report the selected presentation after MP4 edits.
        if (ac4) duration = m_ac4.duration();

        unsigned channels = 2;
        std::string render;
        const auto profile = ac4 ? joc_decode::Ac4Input::profile_for(settings) : settings.hrtf_file;
        if (ims) {
            render = profile.empty() ? "IMS stereo" : "IMS binaural";
        } else if (settings.output == joc_decode::Output::kBinaural) {
            channels = 2;
            render = binaural_render_name(settings, ac4);
        } else {
            const unsigned layout_channels = joc_decode::speaker_channels(settings.speaker_layout);
            channels = layout_channels != 0 ? layout_channels : 6;
            render = "speaker " + settings.speaker_layout;
        }
        const unsigned mask = channel_map_for(channels);
        // The custom field and the log line state the delivery format, because it
        // is the one thing about the output that a listener cannot hear.
        if (settings.force_int24) render += ", 24-bit delivery";

        info.info_set("codec", ims ? "AC-4 IMS" : ac4 ? "AC-4 A-JOC" : "E-AC-3 JOC");
        info.info_set("codec_long", ims ? "AC-4 Immersive Stereo" :
                      ac4 ? "AC-4 Advanced Joint Object Coding" : "E-AC-3 JOC");
        info.info_set("encoding", "lossy");
        info.info_set_int("samplerate", kSampleRate);
        // Properties declares the channel count but no channel map: the delivered
        // order is not a WAVE speaker order for most layouts, and the chunk map
        // used for playback only carries the count (see channel_map_for).
        info.info_set_channels_ex(channels, channels == 2 ? mask : 0u);
        // What the component hands over, which is what the host keeps if it writes a
        // file from this stream: float32 by default, int24 when forced.  This is also
        // what foobar2000's own lossless-conversion warning reads
        // (SDK file_info.cpp:is_encoding_float), so it has to use the SDK's convention:
        // 32 bits with "floating-point", or a bit depth that is fixed-point by
        // definition (anything but 32/64, with no extra field at all).
        info.info_set_bitspersample(settings.force_int24 ? 24u : 32u, !settings.force_int24);
        info.set_length(duration);
        m_length = duration;
        // The renderer keeps its room tail, but the stream this component hands over
        // ends where the file ends: the tail is rendering, not playback time.
        if (!ac4) m_engine.set_length(duration);
        if (duration > 0.0) {
            const t_filesize bytes = probe.timecoded ? probe.audio_bytes
                                    : m_file.is_valid() ? m_file->get_size(abort) : filesize_invalid;
            if (bytes != filesize_invalid && bytes > 0) {
                info.info_set_bitrate(static_cast<t_int64>(
                    static_cast<double>(bytes) * 8.0 / duration / 1000.0));
            }
        }
        // Custom fields: visible in Properties and usable as %joc_*% in title
        // formatting, which is how a user can tell a JOC file from a plain one.
        info.info_set("joc_render", render.c_str());
        info.info_set("joc_hrtf", profile.empty() ? "(未设置)" : file_name_of(profile).c_str());
        if (ac4) {
            info.info_set_int(ims ? "ims_samples" : "ajoc_samples",
                              static_cast<t_int64>(m_ac4.sample_count()));
        } else {
            auto frames = probe.frames;
            if (!frames && duration > 0.0)
                frames = static_cast<std::uint64_t>(duration * kSampleRate / 1536.0);
            info.info_set_int("joc_frames", static_cast<t_int64>(frames));
        }
        info.info_set("joc_scan", container ? m_container.detail.c_str()
                                  : ims ? "AC-4 IMS sync frames"
                                  : ac4 ? "AC-4 A-JOC sync frames" : probe.detail.c_str());
        if (probe.timecoded) {
            info.info_set("joc_container", "Blu-ray EB3");
        } else if (container) {
            char text[128] = {};
            std::snprintf(text, sizeof(text), "%s (%s, audio track %u)",
                          joc_container::kind_name(m_container.kind),
                          m_container.codec.empty() ? "E-AC-3" : m_container.codec.c_str(),
                          m_container.audio_index);
            info.info_set("joc_container", text);
        }

        // The file's own reader supplies the tags; nothing above this line is one.
        // Only the metadata is taken over -- its technical information (E-AC-3,
        // 6 channels, the stream's own bitrate) would replace this component's,
        // which is the part that says whether the file is JOC.
        bool have_tags = false;
        if (m_forward_reader.is_valid()) {
            try {
                file_info_impl tags;
                m_forward_reader->get_info(0, tags, abort);
                info.copy_meta(tags);
                have_tags = tags.meta_get_count() != 0;
                joc_log::line("decoder: %u tag field(s) from %s",
                              static_cast<unsigned>(tags.meta_get_count()),
                              m_forward_name.c_str());
            } catch (const pfc::exception& error) {
                joc_log::line("decoder: reading this file's own tags failed: %s", error.what());
            }
        }
        // A reader that answers for the format but has nothing to say about a bare
        // stream is common -- ffmpeg's AC-3 decoder reads no tags at all -- while
        // the file may still carry an ID3v2 or APEv2 tag a tagging tool wrote.
        if (!have_tags && m_input_kind == joc_decode::InputKind::kBare) {
            read_local_tags(m_file, info, abort);
        }

        joc_log::line("decoder: get_info duration=%.3f s channels=%u mask=%s "
                      "render=%s%s",
                      duration, channels,
                      mask_text(mask).c_str(), render.c_str(),
                      container ? " (container)" : "");
    }

    t_filestats2 get_stats2(uint32_t flags, abort_callback& abort) {
        if (m_file.is_valid()) return m_file->get_stats2_(flags, abort);
        if (m_forward_writer.is_valid()) return m_forward_writer->get_stats2_(nullptr, flags, abort);
        throw exception_io_unsupported_format();
    }

    void decode_initialize(unsigned flags, abort_callback& abort) {
        if (m_pcm.is_open()) {
            // open() already positioned the WAV. A replay reuses the same source
            // and needs to rewind both the file and the binaural renderer.
            if (m_pcm_initialized) seek_pcm(0.0, abort);
            m_settings = joc_settings::current();
            m_channels = 2;
            m_channel_config = channel_map_for(m_channels);
            m_buffer.resize(kRunFrames * m_channels);
            m_clipped_samples = 0;
            m_clip_reported = false;
            m_pcm_initialized = true;
            joc_log::line("decoder: PCM takeover ready (binaural, ffmpeg only)");
            return;
        }
        m_settings = joc_settings::current();
        m_settings.input_kind = m_input_kind;
        m_settings.track_id = m_container.track_id;
        m_settings.stream_start_bytes = m_stream_start;
        m_settings.stream_end_bytes = m_stream_end;
        m_settings.length_seconds = m_length;
        if (!m_ac4.is_open()) {
            joc_log::line("decoder: initialize flags=0x%X settings: %s", flags,
                          joc_settings::describe(m_settings).c_str());
        }

        std::string error;
        const bool started = m_ac4.is_open()
            ? m_ac4.start(m_settings, &error, (flags & input_flag_playback) != 0)
            : m_engine.start(m_native_path.get_ptr(), m_settings, &error,
                             [&abort] { return !abort.is_aborting(); });
        abort.check();
        if (!started) {
            joc_log::line("decoder: engine start failed: %s", error.c_str());
            // The message the user sees is in the page's language; the engine's own
            // line stays English and follows it, because it names the file or the
            // stream the failure came from.
            const joc_lang::Language language =
                joc_lang::resolve(joc_settings::read().language);
            const bool missing_model = error.starts_with("HRTF file not found") ||
                                       error.starts_with("choose a Rosella headphone model");
            std::string message = joc_lang::get(language, missing_model
                ? joc_lang::Text::kErrorHrtfNeeded : joc_lang::Text::kErrorRenderStream);
            message += "\n";
            message += error;
            // Logged as well: the dialog the host shows is not part of a support log,
            // and which language was in effect is part of the report.
            joc_log::line("decoder: reporting to the user (%s):\n%s",
                          language == joc_lang::Language::kEnglish ? "english" : "chinese",
                          message.c_str());
            throw exception_io_data(message.c_str());
        }
        if (m_ac4.is_open()) {
            const std::string output = m_ac4.is_ajoc()
                ? (m_ac4.binaural() ? binaural_render_name(m_settings, true) : m_settings.speaker_layout)
                : (m_ac4.binaural() ? "binaural" : "stereo");
            joc_log::line("decoder: AC-4 %s flags=0x%X output=%s gain=%.2f dB target_level=%d",
                          m_ac4.is_ajoc() ? "A-JOC" : "IMS", flags, output.c_str(),
                          m_settings.gain_db, m_settings.dialnorm ? -31 : 0);
        }
        m_channels = m_ac4.is_open() ? m_ac4.channels() : m_engine.channels();
        if (m_channels == 0) m_channels = 2;
        // Only the map the component can describe is declared; see channel_map_for().
        m_channel_config = channel_map_for(m_channels);
        // The swap is a delivery-time reorder of the renderer's own channels, so it
        // only applies when the layout the core rendered is the one being delivered.
        m_swap_channels = joc_decode::SideRearChannels();
        if ((!m_ac4.is_open() || m_ac4.is_ajoc()) && m_settings.swap_side_rear &&
            m_settings.output == joc_decode::Output::kSpeaker &&
            joc_decode::speaker_channels(m_settings.speaker_layout) == m_channels) {
            m_swap_channels = joc_decode::side_rear_channels(m_settings.speaker_layout);
        }
        m_buffer.resize(kRunFrames * m_channels);
        m_frames_delivered = 0;
        m_reported = false;
        m_delivery_mismatches = 0;
        // The clip total belongs to the file rather than to one run of it, so a seek
        // does not clear it: the log line at the end of the stream is a statement
        // about everything this component handed over.
        m_clipped_samples = 0;
        m_clip_reported = false;
        joc_log::line("decoder: engine ready, %u output channel(s), mask=%s, up to %u frames per "
                      "read, delivery=%s",
                      m_channels, mask_text(m_channel_config).c_str(),
                      static_cast<unsigned>(m_ac4.is_open() && !m_ac4.is_ajoc() ? ac4ims::frame_size : kRunFrames),
                      m_settings.force_int24 ? "int24" : "float32");
    }

    bool decode_run(audio_chunk& chunk, abort_callback& abort) {
        abort.check();
        std::string error;
        if (m_pcm.is_open()) {
            const std::size_t pcm_frames = m_pcm.read(m_buffer.data(), kRunFrames, &error);
            if (pcm_frames == 0) {
                if (!error.empty()) {
                    joc_log::line("decoder: PCM read failed: %s", error.c_str());
                    throw exception_io_data(error.c_str());
                }
                return false;
            }
            chunk.set_data_32(m_buffer.data(), pcm_frames,
                              audio_chunk::makeSpec(kSampleRate, m_channels,
                                                    m_channel_config));
            m_frames_delivered += pcm_frames;
            if (!m_reported) {
                m_reported = true;
                joc_log::line("decoder: first %llu PCM frames delivered (binaural)",
                              static_cast<unsigned long long>(pcm_frames));
            }
            return true;
        }
        const auto check = [&abort] { return !abort.is_aborting(); };
        const std::size_t frames = m_ac4.is_open()
            ? m_ac4.read(m_buffer, &error, check)
            : m_engine.read(m_buffer.data(), kRunFrames, &error, check);
        if (frames == 0) {
            abort.check();
            if (!error.empty()) {
                joc_log::line("decoder: read failed: %s", error.c_str());
                throw exception_io_data(error.c_str());
            }
            joc_log::line("decoder: end of stream after %llu frames%s",
                            static_cast<unsigned long long>(m_frames_delivered),
                            m_delivery_mismatches == 0 ? ""
                                                       : " (the delivery changed samples)");
            if (m_clipped_samples != 0) {
                joc_log::line("decoder: forced int24 truncated %llu sample(s) in total",
                              static_cast<unsigned long long>(m_clipped_samples));
            }
            return false;
        }

        // The renderer produces float32 and a chunk holds audio_sample, which is float on
        // 32-bit builds and double on 64-bit ones (SDK audio_math.h): the samples are
        // converted, not copied.  set_data_32() is the SDK's conversion for a float32
        // source, and it sets the channel count, the sample rate and the sample count.
        //
        // A forced int24 delivery goes the other way: the samples are packed to the
        // core's int24 bytes and the host converts them back, so the audio the rest of
        // the pipeline sees is the 24-bit grid rather than the renderer's float -- which
        // is the whole point of the option.  The quantisation happens here and nowhere
        // else, so a sample is rounded once.
        if (m_swap_channels.complete()) {
            joc_decode::swap_side_rear(m_buffer.data(), frames, m_channels, m_swap_channels);
        }
        const float* samples = m_buffer.data();

        double expected_delivered_peak = 0.0;
        if (m_settings.force_int24) {
            m_int24.resize(frames * m_channels * 3);
            const joc_decode::Int24Block block = joc_decode::pack_int24(
                samples, frames * m_channels, m_int24.data());
            m_clipped_samples += block.clipped;
            if (block.clipped != 0 && !m_clip_reported) {
                m_clip_reported = true;
                joc_log::line("decoder: forced int24: %llu sample(s) outside [-1,1] in this "
                              "block are truncated to the edge (the core's clip policy; "
                              "attenuate with the gain setting to avoid it)",
                              static_cast<unsigned long long>(block.clipped));
            }
            chunk.set_data_fixedpoint_signed(m_int24.data(), m_int24.size(), kSampleRate,
                                            m_channels, 24, m_channel_config);
            expected_delivered_peak =
                static_cast<double>(block.peak) / joc_decode::kInt24ImportScale;
        } else {
            chunk.set_data_32(samples, frames,
                              audio_chunk::makeSpec(kSampleRate, m_channels, m_channel_config));
            expected_delivered_peak = peak_of(samples, frames * m_channels);
        }

        m_frames_delivered += frames;
        // A delivery that mangled the samples would be heard as noise rather than reported
        // as a failure, so every chunk is checked: the conversion is exact, and the peak of
        // what the chunk holds has to equal the peak of what the renderer produced -- or,
        // for int24, the peak the packing step actually wrote.
        const double delivered =
            peak_of(chunk.get_data(), chunk.get_sample_count() * chunk.get_channels());
        if (delivered > expected_delivered_peak + 1e-6 + expected_delivered_peak * 1e-6 ||
            delivered < expected_delivered_peak - 1e-6 - expected_delivered_peak * 1e-6) {
            ++m_delivery_mismatches;
            if (m_delivery_mismatches == 1) {
                joc_log::line("decoder: delivery changed the samples: peak %.9f produced, "
                                "%.9f delivered",
                                expected_delivered_peak, delivered);
            }
        }
        if (!m_reported) {
            m_reported = true;
            joc_log::line("decoder: first %llu frames delivered (%u ch, %s), peak %.6f, "
                            "delivered peak %.6f",
                            static_cast<unsigned long long>(frames), m_channels,
                            m_settings.force_int24 ? "int24" : "float32",
                            peak_of(m_buffer.data(), frames * m_channels), delivered);
        }
        return true;
    }

    void decode_seek(double seconds, abort_callback& abort) {
        if (m_pcm.is_open()) {
            seek_pcm(seconds, abort);
            joc_log::line("decoder: PCM seek to %.6f s", seconds);
            return;
        }
        std::string error;
        abort.check();
        const bool ok = m_ac4.is_open()
            ? m_ac4.seek(seconds, &error)
            : m_engine.seek(seconds, m_length, &error, [&abort] { return !abort.is_aborting(); });
        if (!ok) {
            // An aborted seek reports itself as an abort, not as a decode failure.
            abort.check();
            joc_log::line("decoder: seek to %.6f s failed: %s", seconds, error.c_str());
            const joc_lang::Language language =
                joc_lang::resolve(joc_settings::read().language);
            std::string message = joc_lang::get(language, joc_lang::Text::kErrorSeek);
            message += "\n";
            message += error;
            throw exception_io_data(message.c_str());
        }
        // The position reporting and the first-read statistics belong to the run
        // that starts here, not to the one that was interrupted.
        m_frames_delivered = 0;
        m_reported = false;
        m_delivery_mismatches = 0;
        if (m_ac4.is_ajoc()) {
            const auto index = m_ac4.index_progress();
            joc_log::line("decoder: A-JOC seek to %.6f s, indexed_samples=%llu building=%d complete=%d error=%d",
                          seconds, static_cast<unsigned long long>(index.indexed_samples),
                          index.building, index.complete, index.error);
        } else {
            joc_log::line("decoder: seek to %.6f s, the next read starts at the target", seconds);
        }
    }

    bool decode_can_seek() { return true; }

    size_t extended_param(const GUID& type, size_t arg1, void* arg2, size_t arg2size) {
        (void)arg1;
        (void)arg2;
        (void)arg2size;
        // A seek restarts the native decoder and replays the renderer's warm-up,
        // so it is worth avoiding the ones the core would only make speculatively.
        if (type == input_params::seeking_expensive) return 1;
        return 0;
    }

    void retag(const file_info& info, abort_callback& abort) {
        if (!m_forward_writer.is_valid()) throw exception_tagging_unsupported();
        // A single-track input has no commit() of its own -- the SDK wrapper
        // implements it as a no-op -- so the writer's commit has to happen here or
        // nothing reaches the file.
        m_forward_writer->set_info(0, info, abort);
        m_forward_writer->commit(abort);
        joc_log::line("decoder: %u tag field(s) written through %s",
                      static_cast<unsigned>(info.meta_get_count()), m_forward_name.c_str());
    }

    void remove_tags(abort_callback& abort) {
        if (!m_forward_writer.is_valid()) throw exception_tagging_unsupported();
        input_info_writer_v2::ptr v2;
        if (m_forward_writer->service_query_t(v2)) {
            v2->remove_tags(abort);
            return;
        }
        m_forward_writer->remove_tags_fallback(abort);
    }

    static bool g_is_our_path(const char* path, const char* extension) {
        (void)path;
        // Claim by extension, then decide from the contents in open(): a file whose
        // audio is unsupported is handed back with
        // exception_io_unsupported_format, and the core moves on to the next decoder
        // in its priority table.  Containers are included because an E-AC-3 JOC
        // track is commonly wrapped in MP4 or Matroska; the container walk in
        // open() is what keeps the other files cheap to decline.
        if (joc_container::is_container_extension(extension)) return true;
        if (joc_settings::read().take_over_pcm && is_pcm_takeover_extension(extension)) {
            return true;
        }
        return extension && (stricmp_utf8(extension, "ac4") == 0 ||
                             stricmp_utf8(extension, "eac3") == 0 ||
                             stricmp_utf8(extension, "ec3") == 0 ||
                             stricmp_utf8(extension, "eb3") == 0);
    }

    static bool g_is_our_content_type(const char* content_type) {
        if (content_type == nullptr) return false;
        // Leave generic Dolby aliases to the host.
        static const char* const kTypes[] = {"audio/eac3", "audio/eac3joc", "audio/ec3",
                                            "audio/x-eac3", "E-AC-3",      "eac3",
                                            "ec3", "eb3", "audio/eb3",
                                            "ac4", "audio/ac4", "audio/ac-4"};
        for (const char* candidate : kTypes) {
            if (stricmp_utf8(content_type, candidate) == 0) return true;
        }
        return false;
    }

    static GUID g_get_guid() { return g_decoder_guid; }
    static const char* g_get_name() { return "JOC + AC-4 decoder"; }
    static GUID g_get_preferences_guid() { return joc_prefs::page_guid(); }
    static bool g_is_low_merit() { return false; }

private:
    void seek_pcm(double seconds, abort_callback& abort) {
        std::string error;
        if (!m_pcm.seek(seconds, &error)) {
            abort.check();
            joc_log::line("decoder: PCM seek to %.6f s failed: %s", seconds, error.c_str());
            throw exception_io_data(error.c_str());
        }
        m_frames_delivered = 0;
        m_reported = false;
        m_delivery_mismatches = 0;
    }

    service_ptr_t<file> m_file;
    std::string m_path;
    pfc::string8 m_native_path;
    joc_decode::Settings m_settings;
    joc_decode::Engine m_engine;
    joc_decode::Ac4Input m_ac4;
    joc_pcm::Source m_pcm;
    bool m_pcm_initialized = false;
    // The probe and playback use the same native track ID.
    joc_decode::InputKind m_input_kind = joc_decode::InputKind::kBare;
    joc_decode::FileProbe m_probe;
    joc_container::Result m_container;
    std::vector<float> m_buffer;
    // What the host is told about the stream's channel map; see channel_map_for().
    unsigned m_channel_config = 0;
    // int24 delivery: the packed bytes handed to the host, and what the clip caught.
    std::vector<std::uint8_t> m_int24;
    std::uint64_t m_clipped_samples = 0;
    bool m_clip_reported = false;
    unsigned m_channels = 2;
    // Set at open() when the layout has both a side and a rear pair and the
    // setting is on; empty otherwise, which makes the swap a no-op.
    joc_decode::SideRearChannels m_swap_channels;
    std::uint64_t m_frames_delivered = 0;
    bool m_reported = false;
    // Chunks whose delivered samples did not match what the renderer produced.
    std::uint64_t m_delivery_mismatches = 0;
    // Duration get_info() last reported; a seek needs it to tell "past the end"
    // from "inside the file" without decoding anything.
    double m_length = 0.0;
    // The bare audio range excludes both leading and trailing tags.
    std::uint64_t m_stream_start = 0;
    std::uint64_t m_stream_end = 0;
    // The other component that answers for this file's tags, and the one that
    // writes them.  Only the writer exists on an instance opened to retag.
    service_ptr_t<input_info_reader> m_forward_reader;
    service_ptr_t<input_info_writer> m_forward_writer;
    pfc::string8 m_forward_name;
    bool m_write_only = false;
};

static input_singletrack_factory_t<input_joc> g_input_joc_factory;

}  // namespace

DECLARE_FILE_TYPE_EX("eac3;ec3;eb3", "E-AC-3 JOC file", "E-AC-3 JOC files");
DECLARE_FILE_TYPE_EX("ac4", "AC-4 file", "AC-4 files");
