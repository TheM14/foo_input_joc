# foo_input_joc

[English](README.en.md) · [下载安装包](https://github.com/TheM14/foo_input_joc/releases) · [安装与首次播放](#installation-and-first-playback) · [设置](#settings) · [声道顺序](#speaker-layouts-and-channel-order) · [常见问题](#troubleshooting) · [构建](#building-from-source)

**foo_input_joc** 是 Windows 版 foobar2000 的输入组件，可以播放本地文件中的 **E-AC-3 JOC（Dolby Atmos）** 音轨。它将音频对象渲染为 48 kHz PCM，供耳机或最多 16 声道的扬声器系统播放。组件不提供 Atmos 码流直通。

| 使用场景 | 在组件里选择 | 输出 | 需要 Rosella 模型 |
|---|---|---|---|
| 用耳机听 JOC | 双耳（HRTF） | 双耳立体声 | 是 |
| 用音箱听 JOC | 扬声器布局 | 2.0 至 9.1.6 | 否 |
| 用耳机听普通立体声或环绕声 | [接管普通 PCM 源](#pcm-takeover) | 双耳立体声 | 是 |

组件负责识别文件、选择音轨、控制播放和向 foobar2000 交付音频。FFmpeg 解码基础音频，[Dekophony](https://github.com/TheM14/Dekophony) 利用 JOC 数据和对象元数据还原音频对象，再由 Rosella 或 Dolby Equal-Power 渲染器生成输出。Dekophony 已静态链接到 `foo_input_joc.dll`，无需单独安装。

<a name="installation-and-first-playback"></a>

## 安装与首次播放

1. **按 foobar2000 的位数选包。** foobar2000 1.6 和 32 位 2.x 使用 `-x86.fb2k-component`，64 位 2.x 使用 `-x64.fb2k-component`。在 **Preferences → Components → Install** 中选择[安装包](https://github.com/TheM14/foo_input_joc/releases)，应用后重启。组件列表中应出现 **JOC Decoder (powered by Dekophony)**。
2. **配置 FFmpeg。** 自行准备 [FFmpeg](https://ffmpeg.org/download.html) 的 Windows 版本。打开 **Preferences → Tools → JOC 解码器**。若 `ffmpeg` 已在 `PATH` 中，保留默认值即可。否则在 **ffmpeg.exe** 中填写完整路径，例如 `C:\Tools\ffmpeg\bin\ffmpeg.exe`。
3. **选择输出。** 默认使用双耳模式。在 **HRTF 文件** 中选择自备的 Rosella `.personalized_headphone` 模型。模型已包含房间响应。路径留空时，组件会在 DLL 所在目录下查找 `HRTF\binaural.personalized_headphone`。**还没有模型时，可先选择扬声器布局 2.0 播放 JOC**，并保持普通 PCM 接管关闭。
4. **设置解码器优先级。** 在 **Preferences → Decoding** 中，把 **JOC decoder (E-AC-3 JOC / Dolby Atmos)** 移到 **foobar2000 MP4 Demuxer** 和 **foobar2000 Matroska/WebM Reader** 之前。这样组件才有机会检查容器里的音轨。应用设置并重新打开文件。

打开曲目的 **Properties**，若编码格式显示 **`E-AC-3 JOC`**，说明组件已识别出 JOC 音轨。`joc_render` 会显示双耳模式或扬声器布局。双耳模式输出两个声道是正常的。已入库的文件可能需要先执行 **Reload info** 刷新缓存。

## 支持的输入

| 文件类型 | 扩展名 |
|---|---|
| E-AC-3 裸流 | `.eac3` `.ec3` |
| MP4 / MOV | `.mp4` `.m4a` `.m4b` `.m4p` `.m4r` `.mov` |
| Matroska / WebM | `.mkv` `.mka` `.webm` |

组件会检查音轨是否包含 JOC 数据，支持六声道或八声道基础音频。多音轨容器中，组件检查找到的第一条 E-AC-3 音轨，不提供手动选轨。`joc_container` 和日志中的 `audio track` 从 0 开始计数。若 JOC 位于另一条 E-AC-3 音轨，可先将该轨单独封装到受支持的容器中。

默认情况下，非 JOC 文件交给 foobar2000 的其他解码器。组件不接管传输流（`.ts`、`.m2ts`）或 DSD 文件（`.dsf`、`.dff`），也不提供 ADM BWF 导出。

<a name="pcm-takeover"></a>

## 普通 PCM 接管

如果希望把普通立体声、5.1 或 7.1 音频渲染到耳机，可启用 **接管普通 PCM 源（ffmpeg 解码）**。在 **Preferences → Decoding** 中，还需将 JOC 解码器移到相应格式的解码器之前。只听 JOC 时可以保持关闭。

启用后，组件也会尝试接管上表中未检测到 JOC 的音轨，以及下列扩展名的文件。能否播放取决于 FFmpeg 的解码能力和音轨声道数。

| 类型 | 扩展名 |
|---|---|
| 音频文件 | `.wav` `.aif` `.aiff` `.au` `.snd` `.caf` |
| 无损压缩 | `.flac` `.wv` `.ape` `.tta` |
| 其他音乐格式 | `.mp3` `.aac` `.ogg` `.opus` `.wma` `.mpc` |
| 影院音频 | `.ac3` `.dts` `.dtshd` `.dtsma` `.thd` `.mlp` `.truehd` |

- **渲染方式。** 组件按解码后的 2、6、8 个声道分别映射为 2.0、5.1、7.1 的固定声源。TrueHD / MLP 也按普通声道处理，TrueHD Atmos 的对象信息不会保留。
- **输出限制。** 这条路径始终使用 Rosella 模型，交付 48 kHz 双声道 float32。扬声器布局、强制 int24、侧后环绕交换和 Dialnorm 均不适用。
- **启动与磁盘占用。** FFmpeg 需要支持 SoX Resampler（`libsoxr`）。组件先将整条音轨解码为临时 WAV，再开始播放。10 分钟八声道音频约占 879 MiB。跳转和重播复用该文件，关闭音源时自动删除。扫描媒体库时也可能触发整轨解码。

<a name="settings"></a>

## 设置

在 **Preferences → Tools → JOC 解码器** 中修改。应用后重新打开曲目，以便按新设置创建渲染器。

| 选项 | 默认值 | 作用 |
|---|---|---|
| 输出 / 扬声器布局 | 双耳，预选 7.1 | JOC 使用耳机双耳渲染，或按[所选布局](#speaker-layouts-and-channel-order)输出。 |
| HRTF 文件 | 留空 | 指定 Rosella 模型。留空时使用[默认路径](#installation-and-first-playback)。 |
| 双耳模式 | `mid` | 选择模型中的听音距离，`near` 较近，`far` 较远。 |
| 房间尾音（秒） | 5 | 控制双耳渲染结束后的房间响应。填 0 仍使用默认的 5 秒。已知时长会限制实际输出长度。 |
| 应用增益 | 开启，0 dB | 调整渲染增益。若峰值过高，可填负值留出余量。关闭后按 0 dB 处理。 |
| Dolby Dialnorm 响度均衡 | 关闭 | 按码流中的对白响度信息调整电平，目标为 −31 dBFS。仅对六声道 JOC 基础音频生效。 |
| 强制 24bit 输出（int24） | 关闭 | JOC 默认交付 float32。开启后交付定点 int24，超出满刻度的样本会被截断并计入日志。 |
| 交换侧环绕与后环绕声道 | 关闭 | 仅在同时包含两对环绕声道的扬声器布局中交换这两对输出。 |
| 接管普通 PCM 源 | 关闭 | 将支持的非 JOC 音频送入[双耳渲染](#pcm-takeover)。 |
| ffmpeg.exe | `ffmpeg` | 指定可执行文件，或使用 `PATH` 中的 FFmpeg。 |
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
| 找不到模型或无法开始播放 | 确认 FFmpeg 路径指向 `ffmpeg.exe`，检查模型路径和文件权限。用扬声器 2.0 测试同一条 JOC 音轨，可以排除对耳机模型的依赖。 |
| 开启 int24 后转换器仍提示浮点输入 | 对 JOC 文件执行 **Properties → Reload info**。设备位深由 **Preferences → Output** 单独控制。普通 PCM 接管始终交付 float32。 |
| 进度条时长与音轨长度不同 | 容器提供总时长时，组件采用该时长。视频和所选音轨的结束时间可能不同。时长未知时，双耳模式可能额外播放一段房间尾音。 |
| 长文件跳转耗时，或跳转后一瞬与连续播放不同 | JOC 跳转时会从目标之前最多 64 个同步帧处开始渲染，容器内的元数据还要从头读取。普通 PCM 会从目标位置重新开始渲染。 |
| 能读标签但无法保存 | 标签读写交给支持原格式的其他组件。裸流可读取 ID3v2、APEv2 和 ID3v1，组件自身不写入裸流标签。 |

复现问题后，请在**重启播放器前**复制 DLL 旁的 `joc_decoder.log`。每次启动会重新写入该文件，达到 16 MiB 后保留一份 `joc_decoder.log.1`。反馈时请附上播放器和组件版本、输出设置及相关日志片段，并隐去私人路径。

<a name="building-from-source"></a>

## 从源码构建

Windows 下需准备 Git、PowerShell 7、7-Zip、Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载、Windows SDK 和 CMake 3.21 或更新版本。可使用 Visual Studio 附带的 CMake 工具。

```powershell
git clone https://github.com/TheM14/foo_input_joc.git
Set-Location foo_input_joc
git submodule update --init -- third_party/dekophony
pwsh -File tools/setup_sdk.ps1
pwsh -File tools/package.ps1
pwsh -File tools/build_tests.ps1 -Platform Win32 -Test
pwsh -File tools/build_tests.ps1 -Platform x64 -Test
```

`setup_sdk.ps1` 下载 foobar2000 SDK 至 `SDK\`，默认目标 API 为 80。`package.ps1` 用 CMake 构建静态播放库，再用 MSBuild 构建 `Release-Static` 组件，在 `dist\` 生成 x86 和 x64 安装包。测试会读取对应架构的组件资源，因此先构建组件再运行测试。

- **已有工作区**　在切换提交后重新执行上面的 `git submodule update` 命令。正式构建要求 `third_party/dekophony` 干净且与主仓库锁定的提交一致。
- **单架构开发**　执行 `pwsh -File tools/build.ps1 -Platform x64` 生成 `build\x64\foo_input_joc.dll`。32 位目标使用 `Win32`。本地联调可以给 `build.ps1` 和 `build_tests.ps1` 传入 `-DekophonySource <源码目录>`。
- **播放测试**　`tools/deploy.ps1` 和 `tools/run.ps1` 用于独立的便携版 foobar2000。用 `-TestBed` 指定测试目录，`-Platform` 选择架构，运行时通过 `-Play` 指定文件。开发用的 `JOC_*` 环境变量见 `src/settings.cpp`。

## 许可

组件与静态链接的 Dekophony 均采用 [MIT 许可证](LICENSE)。标准数据来源、模型说明等见[第三方声明](THIRD_PARTY_NOTICES.md)。
