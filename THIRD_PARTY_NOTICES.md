# Third-party notices / 第三方通知

本文件记录 64-QMF / 77-hybrid 滤波器组表（`module/rosella_binaural_renderer/src/public_filterbank_tables.cpp`、
`module/joc_rebuilder/src/qmf_tables.h`）与 JOC Huffman 表
（`module/joc_rebuilder/src/bitstream/joc_huffman_tables.h`）的来源，以及 HRTF 数据与
专利的边界说明。

组件静态链接 [Dekophony](https://github.com/TheM14/Dekophony)。下文的 Dekophony 模块路径相对于 `third_party/dekophony/`，对应版本由 Git 子模块锁定。

## Rosella Public 滤波器组

内置系数保留了 Dekophony 早期 Python v1 归档中的六个数组。归档系数来自对 `spatialaudio.dll` 滤波器组响应的测量。使用公开资料独立复现时，64 带 QMF 分析采用 MPEG-4 AAC/SBR 原型窗，10 抽头 QMF 合成采用缩放伴随构造。低频 hybrid 滤波器使用 13 抽头原型。复现结果与内置表的数值误差见 [Rosella 数学文档第 8 节](https://github.com/TheM14/Dekophony/blob/v2.3.0/module/rosella_binaural_renderer/docs/rosella-binaural-math.md#8-77-带到双耳时域波形的合成)。

公开资料包括 ISO/IEC 14496-3/AMD1:2003 第 4.B.18.2 节和 [3GPP TS 26.405 / ETSI TS 126 405 第 5.2.2 节表 1](https://www.etsi.org/deliver/etsi_ts/126400_126499/126405/06.00.00_60/ts_126405v060000p.pdf#page=8)。归档、复现脚本及 FFmpeg 和 FDK AAC 参考表的来源见 [Dekophony 2.3.0 第三方声明](https://github.com/TheM14/Dekophony/blob/v2.3.0/THIRD_PARTY_NOTICES.md#rosella-public-滤波器组)。

## AC-4 解码器

- [AC-4-IMS-Deko v0.1.3](https://github.com/TheM14/AC-4-IMS-Deko/tree/v0.1.3) 提供 IMS 解码和双耳渲染。Copyright (c) 2026 TheM14.
- [Dekophony AC-4 Decoder v1.0.2](https://github.com/TheM14/Dekophony-AC-4-Decoder/tree/v1.0.2) 提供 A-JOC 解码模块。Copyright (c) 2027 TheM14.

两者均使用随包附带的 [MIT 许可证](LICENSE)。A-JOC 解码器的 ASF、A-SPX、QMF 与 A-JOC 码表和参数频带依据 ETSI TS 103 190 第 1、2 部分实现，详见[上游声明](https://github.com/TheM14/Dekophony-AC-4-Decoder/blob/v1.0.2/THIRD_PARTY_NOTICES.md)。

## 其他公开标准来源

### AC-3 / E-AC-3 传输层与通道码表

`module/eac3_decoder/src/eac3_reader.cpp` 的 AC-3 同步帧长度表由 A/52 的
`fscod`/`frmsizecod` 比特率表换算得到（48/44.1/32 kHz 三列），E-AC-3 帧长用标准
`frmsiz` 字段；`module/joc_rebuilder/src/bitstream/joc_parser.cpp` 的 16 bit `chanmap` 位表与
A/52 `acmod` 通道序来自 **ATSC A/52 Annex E**（等同 ETSI TS 102 366 Annex E）的
Table E2.5 / `chanmap` 定义。这些表是按公开标准写的数值，不含任何第三方实现代码。

### 原生 E-AC-3 解码表

`module/eac3_decoder/src/eac3_tables.h` 中的听阈和六维向量码本来自
[ETSI TS 102 366 V1.4.1](https://www.etsi.org/deliver/etsi_ts/102300_102399/102366/01.04.01_60/ts_102366v010401p.pdf)
表 6.15 和 E.3.1 至 E.3.7。对应的 ATSC A/52 表格及系数来源见
[Dekophony 的第三方声明](https://github.com/TheM14/Dekophony/blob/v2.3.0/THIRD_PARTY_NOTICES.md)。

## Rosella 个性化模型

用户自行提供 `.personalized_headphone` 文件。该模型包含听者的 HRTF 与房间响应，组件安装包不分发这些数据。

## 专利说明

标准可公开获取不等于获准实施相关专利。
