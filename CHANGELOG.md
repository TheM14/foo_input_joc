# 更新日志

[English](CHANGELOG.en.md) · [安装与设置](README.md)

## v1.3.0

**新增 AC-4 IMS 和 AC-4 A-JOC 播放支持。** 组件可直接播放 48 kHz 的 `.ac4` 裸流，以及 MP4、M4A 和 MOV 文件中的 AC-4 音轨，无需安装 FFmpeg。

- **AC-4 IMS** 始终输出两声道。选择任意扬声器布局可播放立体声，选择双耳模式可使用现有的 Rosella 耳机模型。若模型路径留空且未找到默认模型，组件会自动播放立体声。
- **AC-4 A-JOC** 支持 Level 3 和 Level 4，可将音频对象渲染到 2.0 至 9.1.6 扬声器布局或 Rosella 双耳输出。播放开始后会在后台建立索引，缩短远距离跳转的等待时间。跳到尚未覆盖的位置仍可能需要等待。
- **Dolby Dialnorm** 同样适用于两种 AC-4 音轨，默认关闭。开启后，解码器根据对白响度元数据将电平调整到 −31 dBFS 的目标值。手动增益独立生效。

### 升级说明

- 组件列表中的名称改为 **JOC + AC-4 Decoder**，设置页位于 **Preferences → Tools → JOC + AC-4 解码器**。升级保留原有设置和解码器优先级。
- 每个容器仅支持一条 AC-4 音轨。若文件同时包含 E-AC-3，组件优先检查 E-AC-3。A-JOC 暂不支持分片 MP4。

## v1.2.0

**支持播放 Blu-ray 模式下生成的 `.eb3` 文件。** 组件内置 [Dekophony 2.2.0](https://github.com/TheM14/Dekophony/tree/v2.2.0)，可直接播放带或不带时间码的 E-AC-3 JOC 音轨，无需转换文件或安装 FFmpeg。

- 带时间码的 EB3 按音频帧组计算时长和定位播放位置。属性页显示的音频码率不计入时间码头。
- 修复 JOC 元数据分散在同一同步帧的多个音频块时，组件可能漏检 JOC 或误读对象重建参数的问题。

## v1.1.0

**播放受支持的 E-AC-3 JOC（Dolby Atmos）音轨不再需要 FFmpeg。** 组件内置 [Dekophony 2.1.0](https://github.com/TheM14/Dekophony/tree/v2.1.0)，可直接解码 E-AC-3 JOC 裸流，并从 MP4、MOV、Matroska 和 WebM 容器中提取和解码 JOC 音轨。

### 升级说明

- **只听 JOC** 的用户可以关闭普通 PCM 接管，无需清除已有的 FFmpeg 路径。双耳渲染仍需自备 Rosella `.personalized_headphone` 模型，扬声器输出无需模型。
- **普通 PCM 接管**仍需支持 `libsoxr` 的 FFmpeg，并会在播放前将整条音轨解码为临时 WAV。路径设置现标为 **FFmpeg (PCM)**。
- 如果普通 PCM 接管无法启动 FFmpeg，组件会把文件交给其他解码器尝试播放。每次启动 foobar2000 后，控制台只在首次遇到此问题时提示。JOC 播放不受影响。

### 播放变化

- **Dolby Dialnorm 响度均衡**在原有 5.1 支持的基础上，新增对 7.1 和 5.1.2 JOC 音轨的支持。此选项默认关闭。若此前已开启，升级后这些八声道音轨也会根据对白响度元数据调整电平，目标为 −31 dBFS。
- **基础音频**改由 Dekophony 逐帧解码，输出采样值可能与 v1.0.0 略有差异。

## v1.0.0

foo_input_joc 现使用 [Dekophony 2.0.0](https://github.com/TheM14/Dekophony/tree/v2.0.0) 重建和渲染 JOC 音频对象。E-AC-3 JOC 播放和普通 PCM 接管共用一套流式接口。

### 升级说明

- 组件列表中的名称改为 **JOC Decoder (powered by Dekophony)**。直接安装对应架构的更新包即可，原有设置和解码器优先级会保留。
- Dekophony 已静态链接到 `foo_input_joc.dll`，无需单独安装。播放仍需 FFmpeg，双耳渲染仍需自备 Rosella `.personalized_headphone` 模型。
- foobar2000 1.6 和 32 位 2.x 使用 x86 包，64 位 2.x 使用 x64 包。安装包随附中英文使用说明、许可证和第三方声明。

### 播放修复

- **6.0 扬声器输出**会正确应用音轨元数据中的扬声器电平修正（Trim）。部分曲目的环绕声电平可能与 v0.6.4 不同。
- **普通 PCM 双耳渲染**修正了 2.0、5.1 和 7.1 输入的声源高度映射，水平声源现在与听者双耳等高。
- **短音频和曲尾**的最后一块 PCM 即使不足 1,536 帧，也会保留有效采样。这修复了部分极短音频完全静音的问题。
- **重复播放**时，foobar2000 可重新初始化同一个 PCM 解码器，从曲首开始播放。此前可能从上次的位置继续，或在播完一遍后不再出声。
- **切换曲目**时，即使下一首的 FFmpeg 进程已经启动，关闭当前 PCM 音源后也能删除临时 WAV 文件。

### 开发与构建

- 通过 `third_party/dekophony` 子模块锁定播放引擎，移除仓库内的旧内核副本。已有工作区请先执行 `git submodule update --init -- third_party/dekophony`。
- JOC 对象重建简化了 QMF 分析中的缩放步骤，增益渐变和输出缩放采用双精度计算。
- 组件与测试使用同一套静态播放库。CI 在 Win32 和 x64 上检查流式接口、声道顺序、环绕声道交换和偏好设置资源。
- 部署和播放测试脚本会检查 foobar2000 的便携模式与架构，只操作指定的测试实例。
