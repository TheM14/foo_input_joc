# foo_input_joc — foobar2000 的 E-AC-3 JOC 输入组件

[English](README.en.md) · [安装](#安装) · [设置](#设置) · [构建](#构建) · [已知限制](#已知限制)

foobar2000 输入组件，播放 **E-AC-3 JOC（Dolby Atmos）** 文件：从 E-AC-3 同步帧里取出 JOC
对象与 OAMD 元数据，与 ffmpeg 解出的核心 PCM（按 `joc_dmx_config_idx` 为 5.1 或 7 通道）配对后实时渲染，输出双耳（HRTF）或
2.0 到 9.1.6 的扬声器布局。`foo_input_joc.dll` 静态链接 [Dekophony](https://github.com/TheM14/Dekophony)，播放还需要 FFmpeg。

输入是裸流 `.eac3` / `.ec3`，或容器里的 E-AC-3 JOC 轨道（`.mp4` `.m4a` `.m4b` `.m4p`
`.m4r` `.mov` `.mkv` `.mka` `.webm`）。默认将非 JOC 文件交回 foobar2000。启用普通 PCM 接管后，支持的非 JOC 文件会通过 FFmpeg 解码。

## 环境要求

* foobar2000 1.6（32 位）或 2.x（32 位与 64 位）。
* 一个 `ffmpeg` 可执行文件，默认从 `PATH` 找，设置页可以指定路径。
* 双耳输出需要一份 HRTF 数据文件。**本仓库不附带**，见 [HRTF 数据](#hrtf-数据)。

## 安装

从 [Releases](../../releases) 下载对应架构的包（`v*` 标签触发的 CI 会把两个架构都附上去），
或按[构建](#构建)自行打出 `dist\` 下的产物；文件名都是
`foo_input_joc-<版本>-<架构>.fb2k-component`。把它拖到 foobar2000 上，或用
Preferences → Components → Install 安装，然后重启。1.6 和 2.x 32 位用 `-x86`，2.x 64 位用
`-x64`。

手工安装就把 `foo_input_joc.dll` 放进当前版本会读取的 `user-components` 子目录：

| foobar2000 | 目录 |
|---|---|
| 1.6 | `<profile>\user-components\foo_input_joc\` |
| 2.x | `<app>\user-components\foo_input_joc\`（portable 模式同样如此） |

子目录是必须的——DLL 直接躺在 `user-components\` 下不会被扫描；放进当前版本不读的目录，或
架构不对，都会**静默忽略**，不会有任何提示。

`tools/deploy.ps1 -TestBed <portable foobar2000>` 是上面手工步骤的脚本版；
`tools/run.ps1 -TestBed <路径> -Play <文件>` 可以无人值守播放并把日志打出来。让 foobar2000
通过 `/exit` 正常退出：被强杀的实例会在 `<profile>\running` 留下标记，下次启动会拒绝加载任何
用户组件。

### 容器需要调一次解码器顺序

foobar2000 按 Preferences → **Decoding** 里的顺序询问解码器，内置的容器读取器也在那张表里。
如果它排在前面接到 MP4 / Matroska 文件，文件就被它拿走，JOC 对象随之丢失——于是听起来只是
普通 E-AC-3。

所以要把 **JOC decoder (E-AC-3 JOC / Dolby Atmos)** 提到 **foobar2000 MP4 Demuxer** 与 **foobar2000
Matroska/WebM Reader** 之前。裸流 `.eac3` / `.ec3` 不受这个顺序影响。

## 设置

Preferences → Tools → **JOC 解码器**：

* **输出** —— **双耳（HRTF）**，或 **扬声器布局**：2.0 到 9.1.6，布局名与声道顺序见[下表](#扬声器布局与声道顺序)；
* **双耳模式**（near / mid / far）与房间**尾音**秒数；
* **HRTF** —— **Rosella 个性化模型**。路径留空表示用默认位置
  `<组件目录>\HRTFinaural.personalized_headphone`；
* **增益** —— 开关加 dB 值。双耳渲染在核心混音不削顶的素材上也可能超过满刻度，衰减放在这里；
* **强制 24bit 输出（int24）** —— 默认关闭，交付 float32。打开后，交付前按内核写 WAV 的 int24
  规则量化（截到 ±1 → ×8388607 → 截断），超范围的样本被截断到边缘、次数记进日志；组件同时把该
  文件的技术信息报成 24bit 定点。渲染本身仍是 float32，这一项说的是交付给 foobar2000 的采样精度，
  不是输出设备的位深（那个在 Preferences → Output 里设置）。**切换这个开关后要刷新文件信息**
  （Properties → Reload info，或把文件从媒体库移除后重新加入）：foobar2000 按文件缓存技术信息，
  缓存没刷新时 Properties 与转换器仍按旧的 32bit 浮点判断，会提示"编码器不支持浮点输入"。
* **交换侧环绕与后环绕声道** —— 默认关闭。打开后，交付前把 `Ls` 与 `Lrs`、`Rs` 与 `Rrs`
  对调（7.1 里是 5↔7、6↔8，从 1 数）。只在这种布局同时有侧环绕和后环绕时生效：
  6.0、7.1、7.1.2、7.1.4、9.1.4、9.1.6；5.1.2/5.1.4 的后两个槽位是天空声道，不会被误换。
  它只改交付 PCM 的声道顺序，不动解码、对象位置与布局定义，float32 与 int24 交付都生效。
* **接管普通 PCM 源（ffmpeg 解码）** —— 默认关闭。打开后接管
  `wav/flac/mp3/aac/ogg/opus/wma/aif/aiff/ac3/dts/dtshd/dtsma/wv/ape/tta/mpc/au/snd/caf/thd/mlp/truehd`，
  由 FFmpeg 解码到 48 kHz float32，再由 Rosella 将 2.0、5.1 或 7.1 输入渲染为双耳音频。这条路径始终交付 float32。
  此时不再把这个文件交给其他解码器。TrueHD/MLP 也接管；带 Atmos 的 TrueHD 经 ffmpeg 解成 PCM 后对象信息会丢失，暂按普通多声道处理。TrueHD 在 MKV 等容器里同样走容器回退，不受扩展名列表限制。DSD（`.dsf/.dff`）不在接管范围。
  `.mp4/.m4a/.mkv/.mka/.mov/.webm` 仍先做 JOC 检测，启用接管后支持的非 JOC 音轨可交给 FFmpeg 解码。
  如果内置解码器在 foobar2000 的 input priority 里排在前面，WAV/AC3/MP3 等文件会先被内置解码器拿走，
  本组件不会收到 open 调用；需要把 **JOC decoder** 提到对应内置解码器之前。
* **Dolby Dialnorm 响度均衡（-31 dBFS）** —— 默认关闭。打开后只对 ffmpeg 解码的 E-AC-3 5.1 core 施加 `-target_level -31`，
  用于按码流 dialnorm 做响度均衡；普通 PCM 和 7 声道 core 不受影响。
* **ffmpeg.exe** 可执行文件路径。
* **界面语言** —— **跟随系统** / **简体中文** / **English**。设置页的全部文字、状态行和用户可见的
  错误信息都用这一项选定的语言，切换后立刻生效；选择存在组件自己的配置里。"跟随系统"按 Windows 的
  界面语言决定：中文（含繁体）用简体中文，其它语言用英文。这一项只影响界面文字，解码与渲染不读它。

页面上的控件都不禁用，状态行会说明当前生效的是什么。中文页面的控件名与上表一致，英文页面是同一些
控件的译文（例如 **Output**、**Speaker layout**、**Binaural mode**、**HRTF file**、**Apply gain**）。

### HRTF 数据

Rosella 个性化耳机模型（`HRTF\binaural.personalized_headphone`）由用户提供，模型内含房间响应。
扬声器布局不需要 HRTF。双耳渲染缺少 HRTF 时会报错并指出它找的是哪个文件。

## 扬声器布局与声道顺序

关闭侧后环绕交换时，组件按下表顺序交付 PCM。

| 布局 | 声道顺序 |
|---|---|
| 2.0 | L, R |
| 3.1 | L, R, C, LFE |
| 4.0 | L, R, Lrs, Rrs |
| 5.1 | L, R, C, LFE, Ls, Rs |
| 6.0 | L, R, Ls, Rs, Lrs, Rrs |
| 7.1 | L, R, C, LFE, Lrs, Rrs, Ls, Rs |
| 5.1.2 | L, R, C, LFE, Ls, Rs, Ltm, Rtm |
| 5.1.4 | L, R, C, LFE, Ls, Rs, Ltf, Rtf, Ltr, Rtr |
| 7.1.2 | L, R, C, LFE, Lrs, Rrs, Ls, Rs, Ltm, Rtm |
| 7.1.4 | L, R, C, LFE, Lrs, Rrs, Ls, Rs, Ltf, Rtf, Ltr, Rtr |
| 9.1.4 | L, R, C, LFE, Lrs, Rrs, Ls, Rs, Ltf, Rtf, Ltr, Rtr, Lw, Rw |
| 9.1.6 | L, R, C, LFE, Lrs, Rrs, Ls, Rs, Ltf, Rtf, Ltr, Rtr, Ltm, Rtm, Lw, Rw |

`4.0` 是本项目补充的 Quad 布局（传统 Quad 的 `FL FR BL BR`），声道为 `L R Lrs Rrs`：前后各一对，
既没有中置也没有 LFE——对象在正前方时由左右两只音箱合成幻像中置，输入里的 LFE 在这种布局下没有
输出声道，按渲染器规则不会混入其它声道。

Properties 只声明声道数。播放时使用 foobar2000 对应声道数的默认掩码，部分布局的物理位置无法用该掩码准确表达。
请按表中的声道编号核对播放器、ASIO 或设备路由。开启侧后环绕交换后，表中的 `Ls` 与 `Lrs`、`Rs` 与 `Rrs` 对调。

配置里的布局名按上表读取；无法识别的名字会记一条日志并回落到 `7.1`。

## 构建

```powershell
git submodule update --init -- third_party/dekophony
pwsh -File tools/setup_sdk.ps1          # 官方 SDK 拉进 SDK/，固定到 target 1.5/1.6
pwsh -File tools/build.ps1              # Win32 -> build\Win32\foo_input_joc.dll
pwsh -File tools/build.ps1 -Platform x64
pwsh -File tools/build_tests.ps1 -Platform x64 -Test
pwsh -File tools/package.ps1            # 两个架构，打包到 dist\*.fb2k-component
```

构建需要 Git、Visual Studio 2022 的 C++ 桌面开发工具和 CMake 3.21 或更高版本。
`tools/build.ps1` 先用 CMake 编译锁定的 Dekophony，再用 MSBuild 构建 `Release-Static` 组件，使用 `/MT` 和 `/fp:precise`。
本地联调可以给构建和测试脚本传 `-DekophonySource <源码目录>`，打包始终使用锁定的子模块。
开发用的 `JOC_*` 环境变量见 `src/settings.cpp`。

排查问题看 DLL 旁边的 `joc_decoder.log`；组件启动时会把自己的版本、核心版本、日志路径写在
里面。日志按**字节**封顶：单个文件写满 16 MiB 就滚到同目录的 `joc_decoder.log.1`（覆盖上一次
滚动，不累积），所以两份加起来不超过 32 MiB，最新的内容始终在 `joc_decoder.log`。滚动之后版本
信息会重写一遍。媒体库扫描会给库里每个容器写日志，体量主要来自这里。

## 已知限制

* 不实现 ADM BWF 输出。
* 扬声器布局到 9.1.6（16 声道）为止；内核输出上限就是 16 声道，见
  [扬声器布局与声道顺序](#扬声器布局与声道顺序)。
* 多声道布局在 Properties 里不声明扬声器位置，播放时的块内映射只是 foobar2000 对该声道数的
  默认值；输出映射要按声道编号自行完成（同上）。
* `joc_dmx_config_idx` 全部五个档位都支持：取床按音频帧配对，床通道数由档位决定（0/3
  为 6 通道，1/2/4 为 8 通道），ffmpeg 只在 6 通道档位传 `-ac 6`。AC-3 核心 + 依赖子流
  （`strmtyp=1`）与"首个音频帧没有 JOC"都按正常情况处理。
* 容器只有在它排在内置容器读取器之前时才会被接管（见[安装](#容器需要调一次解码器顺序)）；核心
  不允许某个解码器去要一个已经被别的条目拿走的文件。这类文件的标签也仍旧归那个读取器。
* 裸流 `.eac3` / `.ec3` 的标签（流前面的 ID3v2，或后面的 APEv2/ID3v1）**能读不能写**：没有
  组件声明可以写裸 E-AC-3，为插入标签重写整个文件也不是本组件该做的事。
* 传输流（`.ts`、`.m2ts`）不接管。
* **强制 24bit 输出**只改变解码器交付的采样精度：交付的 int24 会被 foobar2000 转成它内部的
  浮点，输出设备用什么位深仍由 Preferences → Output 决定，组件不能替它选。超出 ±1 的样本按内核
  的 `continue` 策略截断（双耳渲染可能超过满刻度，需要衰减时用 **Gain**）。
* 已知时长时，组件会限制双耳尾声的交付长度。时长未知时可能听到额外的房间尾声。
* JOC 跳转会预卷最多 64 帧。容器内的元数据需要从头读取，靠近文件末尾的跳转可能更慢。
  普通 PCM 跳转直接从目标位置重新渲染，两种模式下的跳转结果都可能与连续播放不同。

## 许可

组件和静态链接的 Dekophony 均采用 [MIT 许可](LICENSE)。另见[第三方声明](THIRD_PARTY_NOTICES.md)。
