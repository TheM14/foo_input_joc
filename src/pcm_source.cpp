#include "pcm_source.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <vector>

#include "log.h"
#include "win_path.h"

namespace joc_pcm {

namespace {

constexpr std::size_t kFrameSamples = DEKOPHONY_FRAME_SAMPLES;
constexpr std::uint32_t kRate = 48000;
std::atomic<std::uint64_t> g_temp_serial{0};

// Own the output names only while FFmpeg runs and the WAV is being opened.
// An early return must also remove partial output and the diagnostic log.
struct TempFileCleanup {
    const std::wstring& path;
    bool active = true;

    ~TempFileCleanup() {
        if (!active || DeleteFileW(path.c_str())) return;
        const DWORD code = GetLastError();
        if (code != ERROR_FILE_NOT_FOUND) {
            joc_log::line("pcm: could not remove temporary file (Windows error %lu)", code);
        }
    }
};

std::uint16_t u16(const unsigned char* data) {
    return static_cast<std::uint16_t>(data[0] | (data[1] << 8));
}

std::uint32_t u32(const unsigned char* data) {
    return static_cast<std::uint32_t>(data[0]) |
           (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) |
           (static_cast<std::uint32_t>(data[3]) << 24);
}

bool read_exact(std::FILE* file, void* data, std::size_t bytes) {
    return std::fread(data, 1, bytes, file) == bytes;
}

std::uint64_t file_size(std::FILE* file) {
    const long long current = _ftelli64(file);
    _fseeki64(file, 0, SEEK_END);
    const long long end = _ftelli64(file);
    _fseeki64(file, current, SEEK_SET);
    return end < 0 ? 0 : static_cast<std::uint64_t>(end);
}

}  // namespace

Source::~Source() { close(); }

bool Source::decode_temp(const std::string& input_path, const std::string& ffmpeg,
                         unsigned audio_index, std::string* error) {
    wchar_t directory[MAX_PATH] = {};
    const DWORD length = GetTempPathW(MAX_PATH, directory);
    if (length == 0 || length >= MAX_PATH) {
        if (error != nullptr) *error = "cannot locate the temp directory";
        return false;
    }
    std::wstring temp = directory;
    if (!temp.empty() && temp.back() != L'\\') temp.push_back(L'\\');
    temp += L"foo_input_joc_pcm_";
    temp += std::to_wstring(GetCurrentProcessId());
    temp += L"_";
    temp += std::to_wstring(g_temp_serial.fetch_add(1, std::memory_order_relaxed));
    temp += L"_";
    temp += std::to_wstring(GetTickCount64());
    temp += L".wav";
    const std::wstring path = joc_path::to_wide_extended(temp);
    HANDLE reserved = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (reserved == INVALID_HANDLE_VALUE) {
        if (error) *error = "cannot create the temporary WAV";
        return false;
    }
    CloseHandle(reserved);
    TempFileCleanup wav{path};

    std::wstring command = L"\"" + joc_path::to_wide_extended(ffmpeg) + L"\"";
    command += L" -hide_banner -loglevel error -nostdin -y -i \"";
    command += joc_path::to_wide_extended(input_path);
    command += L"\" -map 0:a:";
    command += std::to_wstring(audio_index);
    command += L" -af \"aresample=resampler=soxr:precision=28:osr=48000\" "
               L"-c:a pcm_f32le \"";
    command += path;
    command += L"\"";
    const std::wstring log_path = path + L".log";
    SECURITY_ATTRIBUTES inheritable{};
    inheritable.nLength = sizeof(inheritable);
    inheritable.bInheritHandle = TRUE;
    HANDLE null_input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    &inheritable, OPEN_EXISTING, 0, nullptr);
    if (null_input == INVALID_HANDLE_VALUE) {
        if (error) *error = "cannot open FFmpeg standard input";
        return false;
    }
    HANDLE log = CreateFileW(log_path.c_str(), GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             &inheritable, CREATE_NEW, 0, nullptr);
    if (log == INVALID_HANDLE_VALUE) {
        CloseHandle(null_input);
        if (error) *error = "cannot create the temporary FFmpeg log";
        return false;
    }
    TempFileCleanup diagnostics{log_path};
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = null_input;
    startup.hStdOutput = log;
    startup.hStdError = log;
    PROCESS_INFORMATION process{};
    const BOOL created = CreateProcessW(nullptr, command.data(), nullptr, nullptr,
                                        TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                                        &process);
    CloseHandle(null_input);
    CloseHandle(log);
    if (created == FALSE) {
        launch_failed_ = true;
        if (error != nullptr)
            *error = "PCM takeover requires FFmpeg. Check ffmpeg.exe in Preferences > Tools > JOC + AC-4 decoder";
        return false;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (exit_code != 0) {
        WIN32_FILE_ATTRIBUTE_DATA attributes{};
        const bool wrote_output =
            GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes) != FALSE &&
            (static_cast<std::uint64_t>(attributes.nFileSizeHigh) << 32 |
             attributes.nFileSizeLow) > 44u;
        if (!wrote_output) {
            std::FILE* log_file = _wfopen(log_path.c_str(), L"rbN");
            if (log_file != nullptr) {
                char line[512];
                while (std::fgets(line, sizeof(line), log_file) != nullptr) {
                    std::printf("ffmpeg: %s", line);
                }
                std::fclose(log_file);
            }
            if (error != nullptr) {
                *error = "ffmpeg could not decode the PCM source (exit " +
                         std::to_string(exit_code) + ")";
            }
            return false;
        }
        joc_log::line("pcm: ffmpeg exited with %lu but produced the WAV", exit_code);
    }
    // MSVC 'N' prevents the next decoder's child from inheriting this handle.
    // 'D' gives Windows ownership of deletion when this stream closes. Parse
    // and play from the same handle so neither operation opens an inheritable one.
    file_ = _wfopen(path.c_str(), L"rbND");
    if (file_ == nullptr) {
        if (error != nullptr) *error = "cannot open the decoded WAV";
        return false;
    }
    wav.active = false;
    return true;
}

bool Source::parse_wav(std::FILE* file, Header* header, std::string* error) {
    unsigned char riff[12] = {};
    if (!read_exact(file, riff, sizeof(riff)) || std::memcmp(riff, "RIFF", 4) != 0 ||
        std::memcmp(riff + 8, "WAVE", 4) != 0) {
        if (error != nullptr) *error = "ffmpeg did not produce a RIFF/WAVE file";
        return false;
    }
    Header parsed{};
    bool have_format = false;
    for (;;) {
        unsigned char chunk[8] = {};
        if (!read_exact(file, chunk, sizeof(chunk))) break;
        const std::uint32_t size = u32(chunk + 4);
        const std::uint64_t payload = static_cast<std::uint64_t>(_ftelli64(file));
        if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16u) {
            unsigned char fmt[40] = {};
            const std::size_t fmt_bytes = std::min<std::size_t>(size, sizeof(fmt));
            if (!read_exact(file, fmt, fmt_bytes)) break;
            std::uint16_t format = u16(fmt);
            parsed.channels = u16(fmt + 2);
            parsed.sample_rate = u32(fmt + 4);
            parsed.bits = u16(fmt + 14);
            if (format == 0xFFFEu && fmt_bytes >= 40u) {
                format = u16(fmt + 24);  // WAVEFORMATEXTENSIBLE sub-format
            }
            if (format != 3u || parsed.bits != 32u) {
                if (error != nullptr) *error = "decoded WAV is not 32-bit float";
                return false;
            }
            have_format = true;
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            parsed.data_offset = payload;
            parsed.data_bytes = size;
        }
        _fseeki64(file, static_cast<long long>(payload + size + (size & 1u)), SEEK_SET);
    }
    const std::uint64_t file_bytes = file_size(file);
    if (!have_format || parsed.channels < 2 || parsed.channels > 8 ||
        parsed.data_offset == 0) {
        if (error != nullptr) *error = "decoded WAV has no usable audio data";
        return false;
    }
    if (parsed.data_bytes == 0u || parsed.data_bytes == 0xFFFFFFFFu ||
        parsed.data_offset + parsed.data_bytes > file_bytes) {
        parsed.data_bytes = file_bytes - parsed.data_offset;
    }
    *header = parsed;
    return true;
}

bool Source::open(const std::string& input_path, const joc_decode::Settings& settings,
                  std::string* error) {
    close();
    launch_failed_ = false;
    if (!decode_temp(input_path, settings.ffmpeg_path, settings.audio_index, error)) return false;
    Header header{};
    if (!parse_wav(file_, &header, error)) {
        close();
        return false;
    }
    if (header.sample_rate != kRate) {
        if (error != nullptr) *error = "ffmpeg did not produce 48 kHz audio";
        close();
        return false;
    }
    header_ = header;
    channels_ = header.channels;
    total_frames_ = header.data_bytes / (static_cast<std::uint64_t>(channels_) * 4u);
    length_seconds_ = static_cast<double>(total_frames_) / kRate;
    feed_.assign(kFrameSamples * static_cast<std::size_t>(channels_), 0.0f);

    if (!position_wav(0, error) ||
        !stream_.open(joc_decode::PlaybackStream::Input::kPcmLayout, settings, error)) {
        close();
        return false;
    }
    return true;
}

bool Source::push_block(std::string* error) {
    if (file_ == nullptr || !stream_.is_open() || eof_) return false;
    std::size_t frames = kFrameSamples;
    const std::uint64_t remaining = total_frames_ - frames_read_;
    if (remaining < frames) frames = static_cast<std::size_t>(remaining);
    std::fill(feed_.begin(), feed_.end(), 0.0f);
    if (frames != 0u &&
        std::fread(feed_.data(), sizeof(float), frames * static_cast<std::size_t>(channels_),
                   file_) != frames * static_cast<std::size_t>(channels_)) {
        if (error != nullptr) *error = "cannot read the decoded WAV";
        return false;
    }
    if (frames && !stream_.push_pcm(feed_.data(), frames, channels_, error)) return false;
    frames_read_ += frames;
    if (frames_read_ >= total_frames_ || frames == 0u) eof_ = true;
    return true;
}

std::size_t Source::read(float* destination, std::size_t frames, std::string* error) {
    if (!stream_.is_open() || destination == nullptr || frames == 0u) return 0;
    if (emitted_frames_ >= total_frames_) return 0;
    const std::size_t wanted = static_cast<std::size_t>(
        std::min<std::uint64_t>(frames, total_frames_ - emitted_frames_));
    std::size_t written = 0;
    while (written < wanted) {
        std::size_t produced = 0;
        if (!stream_.pull(destination + written * 2u, wanted - written, produced, error)) {
            return written;
        }
        written += produced;
        if (written == wanted) break;
        if (!eof_) {
            if (!push_block(error)) return written;
            continue;
        }
        if (!flushed_) {
            if (!stream_.flush(error)) return written;
            flushed_ = true;
            continue;
        }
        break;
    }
    emitted_frames_ += written;
    return written;
}

bool Source::seek(double seconds, std::string* error) {
    if (!stream_.is_open() || file_ == nullptr) return false;
    if (seconds < 0.0) seconds = 0.0;
    std::uint64_t frame = static_cast<std::uint64_t>(seconds * kRate + 0.5);
    frame = std::min(frame, total_frames_);
    return stream_.reset(error) && position_wav(frame, error);
}

bool Source::position_wav(std::uint64_t frame, std::string* error) {
    const auto offset = header_.data_offset + frame * static_cast<std::uint64_t>(channels_) * 4u;
    if (_fseeki64(file_, static_cast<long long>(offset), SEEK_SET) != 0) {
        if (error) *error = "cannot seek in the decoded WAV";
        return false;
    }
    frames_read_ = frame;
    emitted_frames_ = frame;
    eof_ = frames_read_ >= total_frames_;
    flushed_ = false;
    return true;
}

void Source::close() {
    stream_.close();
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    feed_.clear();
    frames_read_ = 0;
    emitted_frames_ = 0;
    total_frames_ = 0;
    length_seconds_ = 0.0;
    eof_ = false;
    flushed_ = false;
    channels_ = 0;
}

}  // namespace joc_pcm
