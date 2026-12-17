# foo_input_joc

[简体中文](README.md) · [Downloads](https://github.com/TheM14/foo_input_joc/releases) · [Quick start](#installation-and-first-playback) · [Settings](#settings) · [Channel order](#speaker-layouts-and-channel-order) · [Troubleshooting](#troubleshooting) · [Build](#building-from-source)

**foo_input_joc** plays **E-AC-3 JOC (Dolby Atmos)** tracks from local files in foobar2000 for Windows. It renders audio objects to 48 kHz PCM for headphones or speaker systems with up to 16 channels. Atmos bitstream passthrough is unavailable.

| Listening setup | Select in Preferences | Output | Rosella model required |
|---|---|---|---|
| JOC on headphones | Binaural (HRTF) | Binaural stereo | Yes |
| JOC on speakers | Speaker layout | 2.0 to 9.1.6 | No |
| Stereo or surround music on headphones | [Take over PCM sources](#pcm-takeover) | Binaural stereo | Yes |

The component identifies files, selects a track, controls playback and delivers audio to foobar2000. FFmpeg decodes the underlying audio. [Dekophony](https://github.com/TheM14/Dekophony) reconstructs the audio objects from the JOC data and object metadata, then renders them with Rosella or the Dolby Equal-Power speaker renderer. Dekophony is statically linked into `foo_input_joc.dll` and needs no separate installation.

## Installation and first playback

1. **Match the package to foobar2000.** Use `-x86.fb2k-component` for foobar2000 1.6 or 32-bit 2.x, and `-x64.fb2k-component` for 64-bit 2.x. Select the [package](https://github.com/TheM14/foo_input_joc/releases) in **Preferences → Components → Install**. Apply the changes and restart. Look for **JOC Decoder (powered by Dekophony)** in the component list.
2. **Set up FFmpeg.** Install a Windows build of [FFmpeg](https://ffmpeg.org/download.html). Open **Preferences → Tools → JOC decoder**. If `ffmpeg` is on your `PATH`, keep the default. Otherwise enter the full path in **ffmpeg.exe**, for example `C:\Tools\ffmpeg\bin\ffmpeg.exe`.
3. **Choose an output.** The default is binaural. Under **HRTF file**, select your own Rosella `.personalized_headphone` model. It includes the room response. If you leave the path blank, the component looks for `HRTF\binaural.personalized_headphone` relative to the DLL. **To play JOC without a model, select the 2.0 speaker layout** and leave PCM takeover off.
4. **Set decoder priority.** In **Preferences → Decoding**, move **JOC decoder (E-AC-3 JOC / Dolby Atmos)** above **foobar2000 MP4 Demuxer** and **foobar2000 Matroska/WebM Reader**. This gives the component a chance to check the audio track first. Apply the changes and reopen the file.

**Check playback** by opening the track's **Properties**. The codec should read `E-AC-3 JOC`. The `joc_render` field shows the binaural mode or speaker layout. Two output channels are expected in binaural mode. For files already in the library, use **Reload info** to refresh cached properties.

## Supported inputs

| File type | Extensions |
|---|---|
| Raw E-AC-3 | `.eac3` `.ec3` |
| MP4 / MOV | `.mp4` `.m4a` `.m4b` `.m4p` `.m4r` `.mov` |
| Matroska / WebM | `.mkv` `.mka` `.webm` |

The component checks the audio track for JOC data and supports six- and eight-channel base audio. In a container with multiple tracks, it checks the first E-AC-3 track it finds. There is no manual track selector. Audio track numbers in `joc_container` and the log start at 0. If another E-AC-3 track carries JOC, you can remux that track into a separate supported container.

By default, foobar2000's other decoders handle non-JOC files. The component skips transport streams (`.ts`, `.m2ts`) and DSD files (`.dsf`, `.dff`). It does not export ADM BWF.

## PCM takeover

Enable **Take over PCM sources (FFmpeg)** to listen to ordinary stereo, 5.1 or 7.1 audio on headphones. In **Preferences → Decoding**, move the JOC decoder above the decoders for those formats. Leave this option off if you only want JOC playback.

With takeover enabled, the component also tries non-JOC tracks in the formats listed above and files with the extensions below. Playback depends on the codecs in your FFmpeg build and the decoded channel count.

| Type | Extensions |
|---|---|
| Audio files | `.wav` `.aif` `.aiff` `.au` `.snd` `.caf` |
| Lossless compression | `.flac` `.wv` `.ape` `.tta` |
| Other music formats | `.mp3` `.aac` `.ogg` `.opus` `.wma` `.mpc` |
| Home theater audio | `.ac3` `.dts` `.dtshd` `.dtsma` `.thd` `.mlp` `.truehd` |

- **Rendering.** The component maps 2, 6 or 8 decoded channels to fixed sources in a 2.0, 5.1 or 7.1 layout, respectively. TrueHD and MLP follow the same channel-based path. TrueHD Atmos object metadata is lost during decoding.
- **Output.** This path always requires a Rosella model and delivers 48 kHz stereo float32. Speaker layout, forced int24, side/rear swapping and Dialnorm have no effect here.
- **Startup and disk space.** FFmpeg needs SoX Resampler (`libsoxr`) support. The entire track is decoded to a temporary WAV before playback starts. Ten minutes of eight-channel audio takes about 879 MiB. Seeking and replay reuse the WAV, which is deleted when the source closes. A library scan can also trigger full-track decoding.

## Settings

Open **Preferences → Tools → JOC decoder**. Apply changes and reopen the track to create a renderer with the new settings.

| Option | Default | Effect |
|---|---|---|
| Output / Speaker layout | Binaural, 7.1 preselected | Render JOC for headphones or for the [selected speakers](#speaker-layouts-and-channel-order). |
| HRTF file | Blank | Choose a Rosella model or leave blank to use the [default path](#installation-and-first-playback). |
| Binaural mode | `mid` | Choose the listening distance in the model. Use `near` for closer sources or `far` for more distant ones. |
| Room tail (s) | 5 | Controls the room response after the input ends. Entering 0 still selects the five-second default. A known duration limits the actual output length. |
| Apply gain | On, 0 dB | Adjust rendering gain. Use a negative value to leave headroom for peaks. Turning this off applies 0 dB. |
| Dolby Dialnorm loudness | Off | Adjust levels using the dialogue normalization metadata with a target of −31 dBFS. Applies only to six-channel JOC base audio. |
| Force 24-bit output (int24) | Off | JOC normally delivers float32. Enabling this delivers fixed-point int24 and logs the number of samples clipped at full scale. |
| Swap side and rear channels | Off | Exchange the two surround pairs on speaker layouts that have both. |
| Take over PCM sources | Off | Send supported non-JOC audio through [binaural rendering](#pcm-takeover). |
| ffmpeg.exe | `ffmpeg` | Specify the executable or use the FFmpeg installation on `PATH`. |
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
| The model is missing or playback fails to start | Verify that the FFmpeg path points to `ffmpeg.exe`. Check the model path and read permissions. Try the same JOC track with the 2.0 speaker layout to test playback without a model. |
| The Converter still reports floating-point input after enabling int24 | Use **Properties → Reload info** on the JOC file. Device bit depth is set separately in **Preferences → Output**. PCM takeover always delivers float32. |
| The displayed duration differs from the audio track length | The component uses the overall container duration when available. The video and selected audio track may end at different times. With an unknown duration, binaural playback may include extra room decay. |
| Seeking takes time or sounds different immediately afterward | JOC seeks use up to 64 syncframes of pre-roll. For containers, metadata is also read from the beginning. PCM takeover restarts rendering at the target position. |
| Tags can be read but cannot be saved | Other components handle tag reading and writing for their formats. This component can read ID3v2, APEv2 and ID3v1 tags on raw streams and does not write tags to them. |

After reproducing the problem, copy `joc_decoder.log` from the DLL directory **before restarting foobar2000**. Each launch starts a new log. At 16 MiB the previous log is retained as `joc_decoder.log.1`. When reporting a problem, include the player and component versions, output settings and relevant log lines. Redact private paths before sharing.

## Building from source

On Windows, install Git, PowerShell 7, 7-Zip, Visual Studio 2022 with the Desktop development with C++ workload, the Windows SDK and CMake 3.21 or later. The CMake tools bundled with Visual Studio work as well.

```powershell
git clone https://github.com/TheM14/foo_input_joc.git
Set-Location foo_input_joc
git submodule update --init -- third_party/dekophony
pwsh -File tools/setup_sdk.ps1
pwsh -File tools/package.ps1
pwsh -File tools/build_tests.ps1 -Platform Win32 -Test
pwsh -File tools/build_tests.ps1 -Platform x64 -Test
```

`setup_sdk.ps1` downloads the foobar2000 SDK into `SDK\` and defaults to target API 80. `package.ps1` builds the static playback libraries with CMake, builds the `Release-Static` component with MSBuild and writes both x86 and x64 packages to `dist\`. Build the component before running tests because the tests read resources from the matching DLL.

- **Existing checkout.** After switching revisions, rerun the `git submodule update` command above. A release build requires a clean `third_party/dekophony` checkout at the revision recorded by the parent repository.
- **Single architecture.** Run `pwsh -File tools/build.ps1 -Platform x64` to produce `build\x64\foo_input_joc.dll`. Use `Win32` for 32-bit builds. For local development, `build.ps1` and `build_tests.ps1` accept `-DekophonySource <source directory>`.
- **Playback tests.** Use `tools/deploy.ps1` and `tools/run.ps1` with a separate portable foobar2000 installation. Set `-TestBed` to its directory, select the architecture with `-Platform` and give the run script a file via `-Play`. See `src/settings.cpp` for the `JOC_*` development overrides.

## License

The component and the statically linked Dekophony libraries use the [MIT license](LICENSE). See the [third-party notices](THIRD_PARTY_NOTICES.md) for the sources of the tables defined by audio standards and details about headphone models.
