# foo_input_joc

[简体中文](README.md) · [Downloads](https://github.com/TheM14/foo_input_joc/releases) · [Quick start](#installation-and-first-playback) · [Settings](#settings) · [Channel order](#speaker-layouts-and-channel-order) · [Troubleshooting](#troubleshooting) · [Build](#building-from-source)

**foo_input_joc** plays **E-AC-3 JOC**, **AC-4 IMS** and **AC-4 A-JOC** tracks from local files in foobar2000 for Windows. It outputs 48 kHz PCM for headphones or speaker systems with up to 16 channels. Atmos bitstream passthrough is unavailable.

| Listening setup | Select in Preferences | Output | Rosella model required |
|---|---|---|---|
| JOC or A-JOC on headphones | Binaural (HRTF) | Binaural stereo | Yes |
| JOC or A-JOC on speakers | Speaker layout | 2.0 to 9.1.6 | No |
| AC-4 IMS on headphones | Binaural (HRTF) | Binaural stereo | Yes |
| AC-4 IMS stereo | Any speaker layout | 2.0 | No |
| Stereo or surround music on headphones | [Take over PCM sources](#pcm-takeover) | Binaural stereo | Yes |

**Supported JOC and AC-4 tracks play without FFmpeg.** The component includes [Dekophony 2.3.1](https://github.com/TheM14/Dekophony/tree/v2.3.1), [AC-4-IMS-Deko 0.1.3](https://github.com/TheM14/AC-4-IMS-Deko/tree/v0.1.3) and [Dekophony AC-4 Decoder 1.0.5](https://github.com/TheM14/Dekophony-AC-4-Decoder/tree/v1.0.5). Only [PCM takeover](#pcm-takeover) requires a separate FFmpeg installation.

[Rosella in Dekophony 2.3.1](https://github.com/TheM14/Dekophony/releases/tag/v2.3.1) speeds up binaural rendering for E-AC-3 JOC, AC-4 A-JOC and ordinary PCM. You can keep your existing headphone model and settings. AC-4 IMS uses a separate binaural renderer.

The built-in E-AC-3 decoder is available starting with v1.1.0. Version 1.0.0 still requires FFmpeg for JOC playback.

## Installation and first playback

1. **Match the package to foobar2000.** Use `-x86.fb2k-component` for foobar2000 1.6 or 32-bit 2.x, and `-x64.fb2k-component` for 64-bit 2.x. Select the [package](https://github.com/TheM14/foo_input_joc/releases) in **Preferences → Components → Install**. Apply the changes and restart. Look for **JOC + AC-4 Decoder** in the component list.
2. **Choose an output.** Open **Preferences → Tools → JOC + AC-4 decoder**. The default is binaural. Under **HRTF file**, select your own Rosella `.personalized_headphone` model. It includes the room response. If you leave the path blank, the component looks for `HRTF\binaural.personalized_headphone` relative to the DLL. **To play JOC or A-JOC without a model, select the 2.0 speaker layout** and leave PCM takeover off.
3. **Set decoder priority.** In **Preferences → Decoding**, move **JOC + AC-4 decoder** above **foobar2000 MP4 Demuxer** and **foobar2000 Matroska/WebM Reader**. This gives the component a chance to check the audio track first. Apply the changes and reopen the file.

**Check playback** by opening the track's **Properties**. The codec should read `E-AC-3 JOC`, `AC-4 IMS` or `AC-4 A-JOC`. The `joc_render` field shows the output mode. Two output channels are expected in binaural mode. For files already in the library, use **Reload info** to refresh cached properties.

## Supported inputs

| File type | Extensions |
|---|---|
| Raw E-AC-3 | `.eac3` `.ec3` |
| Blu-ray E-AC-3 JOC with or without timecode | `.eb3` |
| AC-4 IMS / A-JOC in raw streams or MP4 / MOV | `.ac4` `.mp4` `.m4a` `.mov` |
| MP4 / MOV (E-AC-3 JOC) | `.mp4` `.m4a` `.m4b` `.m4p` `.m4r` `.mov` |
| Matroska / WebM (JOC only) | `.mkv` `.mka` `.webm` |

The component supports 48 kHz JOC tracks with 1,536 samples per audio frame and 5.1, 7.1 or 5.1.2 base audio. In a container with multiple tracks, it checks the first E-AC-3 track it finds. There is no manual track selector. Audio track numbers in `joc_container` and the log start at 0. If another E-AC-3 track carries JOC, you can remux that track into a separate supported container.

**AC-4** playback supports 48 kHz raw streams and MP4 / MOV files with a single AC-4 track. If the file also contains E-AC-3, the component checks E-AC-3 first. `ims_samples` or `ajoc_samples` reports the sample count per channel after track edits.

- **IMS** supports one presentation with 2,048 samples per frame. Output is always two channels. Binaural playback uses the same Rosella model and supports IMS mode 0 with one- or two-frame updates and no extra gain. Until the first spatial update, the renderer passes through the original stereo mix. If updates stop, it finishes the current transition and holds the mix until the next update. If the path is blank and the default model is missing, IMS plays in stereo. An invalid explicit path raises an error. Listening distance and room tail settings have no effect on IMS.
- **A-JOC** supports Level 3 and Level 4, including tracks with channel beds. All groups in the first presentation must use A-JOC. It shares the speaker layouts and Rosella binaural renderer with JOC. ISF and fragmented MP4 are unsupported.

The track must be unencrypted and self-contained. Complex MP4 edit lists and fragments that require an external initialization segment may prevent playback. See [Dekophony's native input limitations](https://github.com/TheM14/Dekophony/blob/v2.3.1/module/eac3_decoder/README.en.md).

By default, the component passes unsupported tracks to other foobar2000 decoders. The component skips transport streams (`.ts`, `.m2ts`) and DSD files (`.dsf`, `.dff`). It does not export ADM BWF.

## PCM takeover

Leave this option off if you only play JOC or AC-4. To listen to ordinary stereo, 5.1 or 7.1 audio on headphones, you need a Windows build of [FFmpeg](https://ffmpeg.org/download.html) with `libsoxr` support and a Rosella model.

Enable **Take over PCM sources (FFmpeg)** in **Preferences → Tools → JOC + AC-4 decoder**. If `ffmpeg` is on your `PATH`, keep the default. Otherwise enter the full path to `ffmpeg.exe` in **FFmpeg (PCM)**, for example `C:\Tools\ffmpeg\bin\ffmpeg.exe`. In **Preferences → Decoding**, move the JOC + AC-4 decoder above the decoders for those formats.

With takeover enabled, the component also tries ordinary audio tracks without JOC or AC-4 and files with the extensions below. Playback depends on the codecs in your FFmpeg build and the decoded channel count.

| Type | Extensions |
|---|---|
| Audio files | `.wav` `.aif` `.aiff` `.au` `.snd` `.caf` |
| Lossless compression | `.flac` `.wv` `.ape` `.tta` |
| Other music formats | `.mp3` `.aac` `.ogg` `.opus` `.wma` `.mpc` |
| Home theater audio | `.ac3` `.dts` `.dtshd` `.dtsma` `.thd` `.mlp` `.truehd` |

- **Rendering.** The component maps 2, 6 or 8 decoded channels to fixed sources in a 2.0, 5.1 or 7.1 layout, respectively. TrueHD and MLP follow the same channel-based path. TrueHD Atmos object metadata is lost during decoding.
- **Output.** This path always requires a Rosella model and delivers 48 kHz stereo float32. Speaker layout, forced int24, side/rear swapping and Dialnorm have no effect here.
- **Startup and disk space.** PCM takeover decodes the entire track to a temporary WAV before playback starts. Ten minutes of eight-channel audio takes about 879 MiB. Seeking and replay reuse the WAV, which is deleted when the source closes. A library scan can also trigger full-track decoding. The component decodes JOC and AC-4 one frame at a time without a temporary WAV.

## Settings

Open **Preferences → Tools → JOC + AC-4 decoder**. Apply changes and reopen the track to create a renderer with the new settings.

| Option | Default | Effect |
|---|---|---|
| Output / Speaker layout | Binaural, 7.1 preselected | Render JOC and A-JOC for headphones or for the [selected speakers](#speaker-layouts-and-channel-order). |
| HRTF file | Blank | Choose a Rosella model or leave blank to use the [default path](#installation-and-first-playback). |
| Binaural mode | `mid` | Choose the listening distance in the model. Use `near` for closer sources or `far` for more distant ones. By default, each A-JOC object uses this setting until the track specifies a mode for it, then follows changes in the track. |
| Force selected binaural mode for A-JOC | Off | Applies only to A-JOC binaural output. All objects use the selected mode, including those marked `Off`. Object positions, motion and gain still follow the track. |
| Room tail (s) | 5 | Controls the room response after the input ends. Entering 0 still selects the five-second default. A known duration limits the actual output length. |
| Apply gain | On, 0 dB | Adjust rendering gain. Use a negative value to leave headroom for peaks. Turning this off applies 0 dB. |
| Dolby Dialnorm loudness | Off | Use dialogue normalization metadata to adjust JOC base audio (5.1, 7.1, 5.1.2), IMS and A-JOC to a target of −31 dBFS. |
| Force 24-bit output (int24) | Off | JOC and AC-4 normally deliver float32. Enabling this delivers fixed-point int24 and logs the number of samples clipped at full scale. |
| Swap side and rear channels | Off | Exchange the two surround pairs on speaker layouts that have both. |
| Take over PCM sources | Off | Send supported ordinary audio through [binaural rendering](#pcm-takeover). |
| FFmpeg (PCM) | `ffmpeg` | Only used for PCM takeover. Enter the full path to `ffmpeg.exe` or use the installation on `PATH`. |
| Language | Follow system | Choose 简体中文 or English. The system option uses Simplified Chinese for Chinese Windows display languages and English otherwise. |

## Speaker layouts and channel order

The table lists the PCM channels starting at channel 1 with side/rear swapping off. **Different layouts can have the same channel count.** For example, 7.1 and 5.1.2 both use eight channels. For multichannel audio, Properties reports the count and playback uses foobar2000's default mask for that count. Check your player, ASIO or device routing against the order below.

| Layout | Channels | Output order |
|---|---:|---|
| 2.0 | 2 | `L R` |
| 3.1 | 4 | `L R C LFE` |
| 4.0 | 4 | `L R Lrs Rrs` |
| 5.1 | 6 | `L R C LFE Ls Rs` |
| 6.0 | 6 | `L R Ls Rs Lrs Rrs` |
| 7.1 | 8 | `L R C LFE Lrs Rrs Ls Rs` |
| 5.1.2 | 8 | `L R C LFE Ls Rs Ltm Rtm` |
| 5.1.4 | 10 | `L R C LFE Ls Rs Ltf Rtf Ltr Rtr` |
| 7.1.2 | 10 | `L R C LFE Lrs Rrs Ls Rs Ltm Rtm` |
| 7.1.4 | 12 | `L R C LFE Lrs Rrs Ls Rs Ltf Rtf Ltr Rtr` |
| 9.1.4 | 14 | `L R C LFE Lrs Rrs Ls Rs Ltf Rtf Ltr Rtr Lw Rw` |
| 9.1.6 | 16 | `L R C LFE Lrs Rrs Ls Rs Ltf Rtf Ltr Rtr Ltm Rtm Lw Rw` |

`L` / `R` mean left / right, `C` is center and `LFE` is low-frequency effects. The suffixes `s`, `rs` and `w` indicate side surround, rear surround and front wide. The suffixes `tf`, `tm` and `tr` indicate top front, top middle and top rear.

Enabling the swap exchanges `Ls` with `Lrs` and `Rs` with `Rrs`. In 7.1, channels 5 and 6 trade places with channels 7 and 8. The last two channels of 5.1.2 are height channels and stay in place.

## Troubleshooting

| Symptom | What to check |
|---|---|
| The component is missing from the list | Match the package to your foobar2000 architecture. For manual installation, put `foo_input_joc.dll` in `user-components\foo_input_joc\` under the profile directory for most 1.6 installations or the application directory for 2.x. |
| A container shows plain E-AC-3 or PCM | Check [decoder priority](#installation-and-first-playback) and the selected track in `joc_container` or the log. The value `binaural (PCM takeover)` indicates ordinary PCM rendering. |
| Binaural JOC or A-JOC playback fails | Check the model path and read permissions. Try the same track with the 2.0 speaker layout to test playback without a model. |
| PCM takeover does not work | Check decoder priority, the Rosella model, the `ffmpeg.exe` path and `libsoxr` support. A failure to launch FFmpeg triggers one console message per session. If takeover fails, the component logs the reason and lets other decoders try the file. |
| The Converter still reports floating-point input after enabling int24 | Use **Properties → Reload info** on the JOC or AC-4 file. Device bit depth is set separately in **Preferences → Output**. PCM takeover always delivers float32. |
| The displayed duration differs from the audio track length | JOC uses the overall container duration when available. AC-4 uses the presentation duration reported by the decoder. The video and selected audio track may end at different times. With an unknown duration, binaural playback may include extra room decay. |
| Seeking takes time or sounds different immediately afterward | JOC seeks use up to 64 audio frames of pre-roll. For JOC in containers, the component scans the track from the beginning to the pre-roll point. PCM takeover restarts rendering at the target position. |
| The first long seek in AC-4 is slow | IMS rebuilds decoder state and reuses checkpoints on later seeks. A-JOC indexes the file in the background during playback. Seeking beyond the indexed region takes longer. Binaural rendering also needs pre-roll. |
| Tags can be read but cannot be saved | Other components handle tag reading and writing for their formats. This component can read ID3v2, APEv2 and ID3v1 tags on raw E-AC-3 streams and does not write tags to them. |

After reproducing the problem, copy `joc_decoder.log` from the DLL directory **before restarting foobar2000**. Each launch starts a new log. At 16 MiB the previous log is retained as `joc_decoder.log.1`. When reporting a problem, include the player and component versions, output settings and relevant log lines. Redact private paths before sharing.

## Building from source

On Windows, install Git, PowerShell 7, 7-Zip, Visual Studio 2022 with the Desktop development with C++ workload, the Windows SDK and CMake 3.21 or later. The CMake tools bundled with Visual Studio work as well.

```powershell
git clone https://github.com/TheM14/foo_input_joc.git
Set-Location foo_input_joc
git submodule update --init
pwsh -File tools/setup_sdk.ps1
pwsh -File tools/package.ps1
pwsh -File tools/build_tests.ps1 -Platform Win32 -Test
pwsh -File tools/build_tests.ps1 -Platform x64 -Test
```

`setup_sdk.ps1` downloads the foobar2000 SDK into `SDK\` and defaults to target API 80. `package.ps1` builds the static playback libraries with CMake, builds the `Release-Static` component with MSBuild and writes both x86 and x64 packages to `dist\`. Build the component before running tests because the tests read resources from the matching DLL.

- **Existing checkout.** After switching revisions, rerun the `git submodule update` command above. A release build requires all three submodules under `third_party/` to be clean and at their recorded revisions.
- **Single architecture.** Run `pwsh -File tools/build.ps1 -Platform x64` to produce `build\x64\foo_input_joc.dll`. Use `Win32` for 32-bit builds. For local development, `build.ps1` and `build_tests.ps1` accept `-DekophonySource <source directory>`.
- **AC-4 tests.** Run `build\tests-x64\ac4_input_test.exe [--ajoc] <audio_file> [headphone_model]` to check seeking, cancellation and replay. Use `--ajoc` for A-JOC files and supply a model to include binaural output.
- **Playback tests.** Use `tools/deploy.ps1` and `tools/run.ps1` with a separate portable foobar2000 installation. Set `-TestBed` to its directory, select the architecture with `-Platform` and give the run script a file via `-Play`. See `src/settings.cpp` for the `JOC_*` development overrides.

## License

The component and the statically linked Dekophony, AC-4-IMS-Deko and Dekophony AC-4 Decoder libraries use the [MIT license](LICENSE). See the [third-party notices](THIRD_PARTY_NOTICES.md) for the sources of the tables defined by audio standards and details about headphone models.
