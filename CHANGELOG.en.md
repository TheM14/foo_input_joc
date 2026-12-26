# Changelog

[简体中文](CHANGELOG.md) · [Installation and settings](README.en.md)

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
