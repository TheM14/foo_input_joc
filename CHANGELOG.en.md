# Changelog

[简体中文](CHANGELOG.md) · [Installation and settings](README.en.md)

## v1.3.3

**Faster binaural rendering for E-AC-3 JOC, AC-4 A-JOC and ordinary PCM.** The component now includes [Dekophony 2.3.1](https://github.com/TheM14/Dekophony/tree/v2.3.1) and [Dekophony AC-4 Decoder 1.0.5](https://github.com/TheM14/Dekophony-AC-4-Decoder/tree/v1.0.5).

- In [Dekophony's benchmarks](https://github.com/TheM14/Dekophony/releases/tag/v2.3.1), the Rosella binaural rendering stage alone took about half as long on average in v2.3.1 as in v2.3.0.
- You can keep your existing headphone model and settings. Rosella's rendering latency, object position interpolation and timing of binaural mode changes remain the same.
- AC-4 IMS uses a separate binaural renderer. This update leaves IMS playback and speaker output unchanged.

### Binaural playback in the component

We measured how long each version of the x64 playback engine took to produce the same amount of binaural PCM for each track. The table compares median times across repeated runs. Results vary by hardware and track.

For **JOC and A-JOC**, timings include audio decoding, object reconstruction and binaural rendering. For **ordinary PCM**, timing starts when the engine reads the decoded audio. All measurements exclude initialization and the initial FFmpeg conversion.

| Test track | Reduction in processing time vs. v1.3.2 |
|---|---:|
| E-AC-3 JOC | 27.7% |
| AC-4 A-JOC (20 full-range objects) | 26.9% |
| 7.1 PCM | 45.3% |

## v1.3.2

**Fixed excessive noise and playback interruptions on some AC-4 tracks.** The component now includes [AC-4-IMS-Deko 0.1.3](https://github.com/TheM14/AC-4-IMS-Deko/tree/v0.1.3) and [Dekophony AC-4 Decoder 1.0.4](https://github.com/TheM14/Dekophony-AC-4-Decoder/tree/v1.0.4).

- Corrected the ASF noise sequence and gain calculation that could make spectral noise fill too loud on some IMS and A-JOC tracks.
- If an A-SPX envelope index goes out of range during IMS or A-JOC playback, the decoder keeps playing the core audio. High-frequency extension pauses only on the affected channels and resumes when a valid reference arrives.
- **IMS binaural playback** now continues through gaps in spatial metadata. The renderer plays the original stereo signal until the first update. If later updates are missing, it finishes the current transition and holds the mix until new parameters arrive.

### A-JOC playback improvements

- Added support for A-JOC tracks with channel beds. The decoder now matches each channel to its metadata, including the low-frequency effects (LFE) channel.
- Fixed incorrect levels when an object copied the previous object's gain.
- Initial binaural mode commands no longer affect speaker output. Changes in object position and gain now start at the time specified by the track.
- Fixed decoding failures on some tracks with changes in dialogue configuration, different numbers of metadata updates for the upmix and downmix, or certain reconstruction matrix encodings.

## v1.3.1

**You can now lock AC-4 A-JOC binaural playback to `near`, `mid` or `far`.** Under **Preferences → Tools → JOC + AC-4 decoder**, enable **Force selected binaural mode for A-JOC**, apply the change and reopen the track.

- The option is **off by default** to preserve playback behavior from v1.3.0. Each object follows the binaural mode specified by the track, including changes during playback. Objects without a specified mode use your selection.
- **When enabled**, all objects use your selected mode, including those marked `Off` in the track. Object positions, motion and gain still follow the track.
- Preferences and the `joc_render` field in track properties now show whether playback follows the track or forces your selected mode.

## v1.3.0

**Added playback for AC-4 IMS and AC-4 A-JOC.** The component plays 48 kHz raw `.ac4` streams and AC-4 tracks in MP4, M4A and MOV files without FFmpeg.

- **AC-4 IMS** always outputs two channels. Select any speaker layout for stereo or choose binaural output to use your existing Rosella headphone model. If the model path is blank and the default model is missing, the component falls back to stereo.
- **AC-4 A-JOC** supports Level 3 and Level 4. Render audio objects to speaker layouts from 2.0 to 9.1.6 or to headphones with Rosella. Background indexing starts during playback to speed up long seeks. Seeking beyond the indexed region can still take time.
- **Dolby Dialnorm** now applies to both AC-4 formats. It remains off by default. When enabled, the decoder uses dialogue loudness metadata to adjust the level toward a target of −31 dBFS. Manual gain applies independently.

### Upgrading

- The component is now listed as **JOC + AC-4 Decoder**. Its settings are under **Preferences → Tools → JOC + AC-4 decoder**. Existing settings and decoder priority are preserved.
- The component supports a single AC-4 track per container. If the file also contains E-AC-3, the component checks E-AC-3 first. A-JOC playback does not support fragmented MP4.

## v1.2.0

**The component now plays `.eb3` files encoded in Blu-ray mode.** With [Dekophony 2.2.0](https://github.com/TheM14/Dekophony/tree/v2.2.0) built in, it plays E-AC-3 JOC tracks with or without embedded timecode. No conversion or FFmpeg installation is needed.

- For EB3 files with timecode, the component uses audio frame groups to determine duration and seek positions. The audio bitrate shown in Properties excludes the timecode headers.
- Fixed a problem that could cause the component to miss JOC tracks or misread object reconstruction parameters when metadata spans multiple audio blocks in the same syncframe.

## v1.1.0

**Supported E-AC-3 JOC (Dolby Atmos) tracks now play without FFmpeg.** With [Dekophony 2.1.0](https://github.com/TheM14/Dekophony/tree/v2.1.0) built in, the component reads and decodes JOC audio directly from raw E-AC-3 streams and MP4, MOV, Matroska and WebM files.

### Upgrading

- **If you only play JOC**, you can leave PCM takeover off and keep your existing FFmpeg path. Binaural rendering still requires your own Rosella `.personalized_headphone` model. Speaker output requires no model.
- **PCM takeover** still requires FFmpeg with `libsoxr` support and decodes the entire track to a temporary WAV before playback. The path setting is now labeled **FFmpeg (PCM)**.
- If PCM takeover cannot start FFmpeg, the component lets other decoders try the file and shows a message in the foobar2000 console once per session. JOC playback is unaffected.

### Playback changes

- **Dolby Dialnorm** now supports 7.1 and 5.1.2 JOC tracks alongside 5.1. The setting remains off by default. If you already enabled it, the component now adjusts these eight-channel tracks using their dialogue normalization metadata, with a target of −31 dBFS.
- Dekophony now decodes the **base audio** one frame at a time. Sample values may differ slightly from v1.0.0.

## v1.0.0

foo_input_joc now uses [Dekophony 2.0.0](https://github.com/TheM14/Dekophony/tree/v2.0.0) to reconstruct and render JOC audio objects. E-AC-3 JOC playback and PCM takeover share the same streaming API.

### Upgrading

- The component now appears as **JOC Decoder (powered by Dekophony)**. Install the matching package over your existing version to keep your settings and decoder priority.
- Dekophony is statically linked into `foo_input_joc.dll`. No separate Dekophony runtime is required. Playback still requires FFmpeg, and binaural rendering still requires your own Rosella `.personalized_headphone` model.
- Use the x86 package for foobar2000 1.6 or 32-bit 2.x, and x64 for 64-bit 2.x. Both packages include Chinese and English guides, the license and third-party notices.

### Playback fixes

- **6.0 speaker output** now honors the speaker trim in the track metadata. Surround levels may differ from v0.6.4 on affected tracks.
- **Binaural PCM rendering** now places horizontal sources at ear level for stereo, 5.1 and 7.1 input.
- **Short clips and track endings** now retain valid samples when the final PCM block contains fewer than 1,536 frames. This also fixes silence on some very short clips.
- **Replay** now starts at the beginning when foobar2000 reinitializes the same PCM decoder. Previously, playback could resume at the old position or stay silent after the first pass.
- **Track changes** now release the temporary WAV when the PCM source closes, even if FFmpeg has already started decoding the next track.

### Development and builds

- The pinned `third_party/dekophony` submodule replaces the vendored kernel. For an existing checkout, run `git submodule update --init -- third_party/dekophony` before building.
- JOC reconstruction simplifies scaling during QMF analysis and uses double precision for gain ramps and output scaling.
- The component and tests use the same static playback libraries. CI checks the streaming API, channel order, surround channel swapping and preferences resources on Win32 and x64.
- Deployment and playback test scripts check the foobar2000 architecture and portable mode, and operate only on the specified test instance.
