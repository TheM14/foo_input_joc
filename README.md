# foo_input_joc

[English](README.en.md) · [下载安装包](https://github.com/TheM14/foo_input_joc/releases) · [安装与首次播放](#installation-and-first-playback) · [设置](#settings) · [声道顺序](#speaker-layouts-and-channel-order) · [常见问题](#troubleshooting) · [构建](#building-from-source)

**foo_input_joc** 是 Windows 版 foobar2000 的输入组件，可以播放本地文件中的 **E-AC-3 JOC**、**AC-4 IMS** 和 **AC-4 A-JOC** 音轨。它输出 48 kHz PCM，供耳机或最多 16 声道的扬声器系统播放。组件不提供 Atmos 码流直通。

| 使用场景 | 在组件里选择 | 输出 | 需要 Rosella 模型 |
|---|---|---|---|
| 用耳机听 JOC 或 A-JOC | 双耳（HRTF） | 双耳立体声 | 是 |
| 用音箱听 JOC 或 A-JOC | 扬声器布局 | 2.0 至 9.1.6 | 否 |
| 用耳机听 AC-4 IMS | 双耳（HRTF） | 双耳立体声 | 是 |
| 听 AC-4 IMS 立体声 | 任意扬声器布局 | 2.0 | 否 |
| 用耳机听普通立体声或环绕声 | [接管普通 PCM 源](#pcm-takeover) | 双耳立体声 | 是 |

**播放受支持的 JOC 和 AC-4 音轨无需安装 FFmpeg。** 组件内置 [Dekophony 2.3.1](https://github.com/TheM14/Dekophony/tree/v2.3.1)、[AC-4-IMS-Deko 0.1.3](https://github.com/TheM14/AC-4-IMS-Deko/tree/v0.1.3) 和 [Dekophony AC-4 Decoder 1.0.5](https://github.com/TheM14/Dekophony-AC-4-Decoder/tree/v1.0.5)。只有[普通 PCM 接管](#pcm-takeover)需要另行准备 FFmpeg。

[新版 Rosella](https://github.com/TheM14/Dekophony/releases/tag/v2.3.1) 提升了 E-AC-3 JOC、AC-4 A-JOC 和普通 PCM 的双耳渲染性能，无需更换耳机模型或调整设置。AC-4 IMS 仍使用独立的双耳渲染器。

组件从 v1.1.0 起内置 E-AC-3 解码器。使用 v1.0.0 播放 JOC 仍需配置 FFmpeg。

<a name="installation-and-first-playback"></a>

## 安装与首次播放

1. **按 foobar2000 的位数选包。** foobar2000 1.6 和 32 位 2.x 使用 `-x86.fb2k-component`，64 位 2.x 使用 `-x64.fb2k-component`。在 **Preferences → Components → Install** 中选择[安装包](https://github.com/TheM14/foo_input_joc/releases)，应用后重启。组件列表中应出现 **JOC + AC-4 Decoder**。
2. **选择输出。** 打开 **Preferences → Tools → JOC + AC-4 解码器**。默认使用双耳模式，在 **HRTF 文件** 中选择自备的 Rosella `.personalized_headphone` 模型。模型已包含房间响应。路径留空时，组件会在 DLL 所在目录下查找 `HRTF\binaural.personalized_headphone`。**还没有模型时，可先选择扬声器布局 2.0 播放 JOC 或 A-JOC**，并保持普通 PCM 接管关闭。
3. **设置解码器优先级。** 在 **Preferences → Decoding** 中，把 **JOC + AC-4 decoder** 移到 **foobar2000 MP4 Demuxer** 和 **foobar2000 Matroska/WebM Reader** 之前。这样组件才有机会检查容器里的音轨。应用设置并重新打开文件。

打开曲目的 **Properties**，编码格式应显示 `E-AC-3 JOC`、`AC-4 IMS` 或 `AC-4 A-JOC`。`joc_render` 会显示实际输出模式。双耳模式输出两个声道是正常的。已入库的文件可能需要先执行 **Reload info** 刷新缓存。

## 支持的输入

| 文件类型 | 扩展名 |
|---|---|
| E-AC-3 裸流 | `.eac3` `.ec3` |
| Blu-ray E-AC-3 JOC（带或不带时间码） | `.eb3` |
| AC-4 IMS / A-JOC 裸流或 MP4 / MOV | `.ac4` `.mp4` `.m4a` `.mov` |
| MP4 / MOV（E-AC-3 JOC） | `.mp4` `.m4a` `.m4b` `.m4p` `.m4r` `.mov` |
| Matroska / WebM（仅 JOC） | `.mkv` `.mka` `.webm` |

组件支持 48 kHz、每个音频帧 1536 个采样的 JOC 音轨，基础音频可以是 5.1、7.1 或 5.1.2。多音轨容器中，组件检查找到的第一条 E-AC-3 音轨，不提供手动选轨。`joc_container` 和日志中的 `audio track` 从 0 开始计数。若 JOC 位于另一条 E-AC-3 音轨，可先将该轨单独封装到受支持的容器中。

**AC-4** 支持 48 kHz 裸流和仅含一条 AC-4 音轨的 MP4 / MOV 容器。若文件同时包含 E-AC-3，组件优先检查 E-AC-3。`ims_samples` 或 `ajoc_samples` 显示按音轨编辑范围裁切后的每声道采样数。

- **IMS** 支持单呈现、每帧 2048 个采样的码流，始终输出两声道。双耳渲染使用同一份 Rosella 模型，支持 IMS 模式 0、无附加增益的一帧或两帧参数更新。首次收到空间参数前播放原始立体声，此后若缺少更新，渲染器会完成当前渐变并保持混音。路径留空且找不到默认模型时播放立体声，手动指定无效路径时会报错。听音距离和房间尾音设置不影响 IMS。
- **A-JOC** 支持 Level 3 和 Level 4，包括带床声道的音轨。首个呈现中的所有组都须为 A-JOC。A-JOC 与 JOC 共用扬声器布局和 Rosella 双耳渲染器。暂不支持 ISF 和分片 MP4。

容器需包含未加密、可独立读取的音轨。复杂的 MP4 编辑列表、依赖外部初始化段的片段等可能无法播放，详见 [Dekophony 原生输入限制](https://github.com/TheM14/Dekophony/blob/v2.3.1/module/eac3_decoder/README.md)。

默认情况下，组件将不支持的音轨交给 foobar2000 的其他解码器。组件不接管传输流（`.ts`、`.m2ts`）或 DSD 文件（`.dsf`、`.dff`），也不提供 ADM BWF 导出。

<a name="pcm-takeover"></a>

## 普通 PCM 接管

只听 JOC 或 AC-4 时可保持此功能关闭。如果希望把普通立体声、5.1 或 7.1 音频渲染到耳机，请准备支持 `libsoxr` 的 Windows 版 [FFmpeg](https://ffmpeg.org/download.html) 和 Rosella 模型。

在 **Preferences → Tools → JOC + AC-4 解码器** 中启用 **接管普通 PCM 源（ffmpeg 解码）**。若 `ffmpeg` 已在 `PATH` 中，保留默认值即可。否则在 **FFmpeg (PCM)** 中填写 `ffmpeg.exe` 的完整路径，例如 `C:\Tools\ffmpeg\bin\ffmpeg.exe`。再到 **Preferences → Decoding** 将 JOC + AC-4 解码器移到相应格式的解码器之前。

启用后，组件也会尝试接管未检测到 JOC 或 AC-4 的普通音轨，以及下列扩展名的文件。能否播放取决于 FFmpeg 的解码能力和音轨声道数。

| 类型 | 扩展名 |
|---|---|
| 音频文件 | `.wav` `.aif` `.aiff` `.au` `.snd` `.caf` |
| 无损压缩 | `.flac` `.wv` `.ape` `.tta` |
| 其他音乐格式 | `.mp3` `.aac` `.ogg` `.opus` `.wma` `.mpc` |
| 影院音频 | `.ac3` `.dts` `.dtshd` `.dtsma` `.thd` `.mlp` `.truehd` |

- **渲染方式。** 组件按解码后的 2、6、8 个声道分别映射为 2.0、5.1、7.1 的固定声源。TrueHD / MLP 也按普通声道处理，TrueHD Atmos 的对象信息不会保留。
- **输出限制。** 这条路径始终使用 Rosella 模型，交付 48 kHz 双声道 float32。扬声器布局、强制 int24、侧后环绕交换和 Dialnorm 均不适用。
- **启动与磁盘占用。** 普通 PCM 接管会先将整条音轨解码为临时 WAV，再开始播放。10 分钟八声道音频约占 879 MiB。跳转和重播复用该文件，关闭音源时自动删除。扫描媒体库时也可能触发整轨解码。JOC 和 AC-4 按帧解码，无需临时 WAV。

<a name="settings"></a>

## 设置

在 **Preferences → Tools → JOC + AC-4 解码器** 中修改。应用后重新打开曲目，以便按新设置创建渲染器。

| 选项 | 默认值 | 作用 |
|---|---|---|
| 输出 / 扬声器布局 | 双耳，预选 7.1 | JOC 和 A-JOC 使用耳机双耳渲染，或按[所选布局](#speaker-layouts-and-channel-order)输出。 |
| HRTF 文件 | 留空 | 指定 Rosella 模型。留空时使用[默认路径](#installation-and-first-playback)。 |
| 双耳模式 | `mid` | 选择模型中的听音距离，`near` 较近，`far` 较远。A-JOC 默认优先使用音轨为每个对象指定的模式，并跟随其变化。未指定的对象使用这里的选择。 |
| 强制 A-JOC 使用所选双耳模式 | 关闭 | 仅影响 A-JOC 双耳输出。开启后，所有对象统一使用所选模式，包括标记为 `Off` 的对象。位置、运动和增益仍随音轨变化。 |
| 房间尾音（秒） | 5 | 控制双耳渲染结束后的房间响应。填 0 仍使用默认的 5 秒。已知时长会限制实际输出长度。 |
| 应用增益 | 开启，0 dB | 调整渲染增益。若峰值过高，可填负值留出余量。关闭后按 0 dB 处理。 |
| Dolby Dialnorm 响度均衡 | 关闭 | 根据对白响度元数据调整 JOC 基础音频（5.1、7.1、5.1.2）、IMS 和 A-JOC 的电平，目标为 −31 dBFS。 |
| 强制 24bit 输出（int24） | 关闭 | JOC 和 AC-4 默认交付 float32。开启后交付定点 int24，超出满刻度的样本会被截断并计入日志。 |
| 交换侧环绕与后环绕声道 | 关闭 | 仅在同时包含两对环绕声道的扬声器布局中交换这两对输出。 |
| 接管普通 PCM 源 | 关闭 | 将支持的普通音频送入[双耳渲染](#pcm-takeover)。 |
| FFmpeg (PCM) | `ffmpeg` | 仅用于普通 PCM 接管。指定 `ffmpeg.exe` 的完整路径，或使用 `PATH` 中的 FFmpeg。 |
| 界面语言 | 跟随系统 | 可选简体中文或 English。跟随系统时，中文 Windows 界面使用简体中文，其余使用英文。 |

<a name="speaker-layouts-and-channel-order"></a>

## 扬声器布局与声道顺序

下表从第 1 声道开始，列出关闭侧后环绕交换时的实际 PCM 顺序。**相同声道数可以对应不同布局**，例如 7.1 和 5.1.2 都有八个声道。多声道属性只声明声道数，播放时使用 foobar2000 对该声道数的默认掩码。请按下表核对播放器、ASIO 或设备的通道分配。

| 布局 | 声道数 | 输出顺序 |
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

`L` / `R` 表示左 / 右，`C` 为中置，`LFE` 为低频效果。后缀 `s`、`rs`、`w` 分别表示侧环绕、后环绕、前方宽声道，`tf`、`tm`、`tr` 分别表示顶部前方、中间、后方。

开启交换后，`Ls` 与 `Lrs`、`Rs` 与 `Rrs` 对调。例如 7.1 的第 5、6 声道与第 7、8 声道互换。5.1.2 的最后两个声道是顶部声道，不参与交换。

<a name="troubleshooting"></a>

## 常见问题

| 现象 | 排查方法 |
|---|---|
| 组件未出现在列表中 | 核对播放器位数和安装包。手动安装时将 `foo_input_joc.dll` 放在 `user-components\foo_input_joc\` 下。1.6 通常从配置目录加载，2.x 从程序目录加载。 |
| 容器只显示普通 E-AC-3 或 PCM | 先检查[解码器顺序](#installation-and-first-playback)，再核对 `joc_container` 或日志里的选轨记录。`binaural (PCM takeover)` 表示当前使用普通 PCM 接管。 |
| JOC 或 A-JOC 双耳播放失败 | 检查模型路径和文件权限。用扬声器 2.0 测试同一条音轨，可以排除对耳机模型的依赖。 |
| 普通 PCM 接管未生效 | 检查解码器优先级、Rosella 模型、`ffmpeg.exe` 路径和 `libsoxr` 支持。无法启动 FFmpeg 时，控制台会提示一次。接管失败时，组件会交回其他解码器，并在日志中记录原因。 |
| 开启 int24 后转换器仍提示浮点输入 | 对 JOC 或 AC-4 文件执行 **Properties → Reload info**。设备位深由 **Preferences → Output** 单独控制。普通 PCM 接管始终交付 float32。 |
| 进度条时长与音轨长度不同 | AC-4 使用解码器报告的节目时长。JOC 优先使用容器总时长，视频和所选音轨的结束时间可能不同。时长未知时，双耳模式可能额外播放一段房间尾音。 |
| 长文件跳转耗时，或跳转后一瞬与连续播放不同 | JOC 跳转时会预先渲染目标之前最多 64 个音频帧。容器内的 JOC 音轨还需从头扫描到预卷起点。普通 PCM 会从目标位置重新开始渲染。 |
| AC-4 首次远距离跳转较慢 | IMS 首次跳转需要恢复解码状态，后续可复用检查点。A-JOC 开始播放后会在后台建立索引，跳到尚未覆盖的位置仍需等待。多对象双耳渲染还需预卷。 |
| 能读标签但无法保存 | 标签读写交给支持原格式的其他组件。E-AC-3 裸流可读取 ID3v2、APEv2 和 ID3v1，组件自身不写入裸流标签。 |

复现问题后，请在**重启播放器前**复制 DLL 旁的 `joc_decoder.log`。每次启动会重新写入该文件，达到 16 MiB 后保留一份 `joc_decoder.log.1`。反馈时请附上播放器和组件版本、输出设置及相关日志片段，并隐去私人路径。

<a name="building-from-source"></a>

## 从源码构建

Windows 下需准备 Git、PowerShell 7、7-Zip、Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载、Windows SDK 和 CMake 3.21 或更新版本。可使用 Visual Studio 附带的 CMake 工具。

```powershell
git clone https://github.com/TheM14/foo_input_joc.git
Set-Location foo_input_joc
git submodule update --init
pwsh -File tools/setup_sdk.ps1
pwsh -File tools/package.ps1
pwsh -File tools/build_tests.ps1 -Platform Win32 -Test
pwsh -File tools/build_tests.ps1 -Platform x64 -Test
```

`setup_sdk.ps1` 下载 foobar2000 SDK 至 `SDK\`，默认目标 API 为 80。`package.ps1` 用 CMake 构建静态播放库，再用 MSBuild 构建 `Release-Static` 组件，在 `dist\` 生成 x86 和 x64 安装包。测试会读取对应架构的组件资源，因此先构建组件再运行测试。

- **已有工作区**　在切换提交后重新执行上面的 `git submodule update` 命令。正式构建要求 `third_party/` 下的三个子模块均干净且与主仓库锁定的提交一致。
- **单架构开发**　执行 `pwsh -File tools/build.ps1 -Platform x64` 生成 `build\x64\foo_input_joc.dll`。32 位目标使用 `Win32`。本地联调可以给 `build.ps1` 和 `build_tests.ps1` 传入 `-DekophonySource <源码目录>`。
- **AC-4 测试**　`build\tests-x64\ac4_input_test.exe [--ajoc] <音频文件> [耳机模型]` 检查定位、取消和重播。测试 A-JOC 时加上 `--ajoc`，提供模型时同时检查双耳输出。
- **播放测试**　`tools/deploy.ps1` 和 `tools/run.ps1` 用于独立的便携版 foobar2000。用 `-TestBed` 指定测试目录，`-Platform` 选择架构，运行时通过 `-Play` 指定文件。开发用的 `JOC_*` 环境变量见 `src/settings.cpp`。

## 许可

组件与静态链接的 Dekophony、AC-4-IMS-Deko 和 Dekophony AC-4 Decoder 均采用 [MIT 许可证](LICENSE)。标准数据来源、模型说明等见[第三方声明](THIRD_PARTY_NOTICES.md)。
