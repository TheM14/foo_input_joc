# 更新日志

[English](CHANGELOG.en.md) · [安装与设置](README.md)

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
