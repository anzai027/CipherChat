# 第三方组件及交付条件

课程候选仅供本地构建和演示。项目负责人未指定 CipherChat 整体开源许可。不得凭本清单直接对外散发二进制。交付他人前确认课程授权、全部相容许可及对应源码提供方式，未确认时仅保留本地演示，按源码指南由使用者自行从官方取得依赖。未包含 Microsoft 运行库安装程序、Python 或 OpenSSL。

组件与来源 | 实际用途 | 许可、随附文件与再分发注意事项
---|---|---
[libsignal v0.109.1](https://github.com/signalapp/libsignal/tree/10415b1cce9e96880e6c0161d0380ec133790efc) 与 [SPQR v1.7.0](https://github.com/signalapp/SparsePostQuantumRatchet/tree/v1.7.0) | Rust 通过 C 接口提供 Signal 会话及棘轮 | Signal Messenger, LLC，AGPL-3.0，见 LICENSES/libsignal.txt 和 SPQR.txt。按[原文](https://www.gnu.org/licenses/agpl-3.0.html)处理组合作品许可、完整对应源码及修改声明，修改版远程交互注意第 13 条。仅有 Cargo.lock 或私有地址不等于已履行源码提供义务。
[Qt Base 与 Declarative 6.12.1](https://download.qt.io/official_releases/qt/6.12/6.12.1/) | 动态链接 Core、GUI、Quick、QML、Network、SQL、插件和测试 | The Qt Company Ltd. 及贡献者。对适用 LGPLv3 的模块附 LGPL3.txt 与 GPL3.txt，保留替换、重链接和为调试修改而逆向的权利，提供相应库源码及安装信息。逐项核对[Qt 义务](https://www.qt.io/licensing/open-source-lgpl-obligations)，勿将整个 SDK 当作 LGPL。
[SQLite 3.54.1](https://sqlite.org/) | Qt QSQLITE 插件内置数据库 | 公有领域，版本来自 Qt SDK 组件清单
[libsodium 1.0.22](https://github.com/jedisct1/libsodium/tree/1.0.22-RELEASE) | Argon2id、加密历史、附件流 | ISC，保留 sodium.txt 中版权及许可
[ZXing-C++ 2.3.0](https://github.com/zxing-cpp/zxing-cpp/tree/v2.3.0) | 二维码，静态链接 | Apache-2.0，附 ZXing.txt，保留适用 NOTICE 和变更说明
[OpenSSL 3.5.7](https://openssl-library.org/) | 外部命令行生成演示证书 | Apache-2.0，用户安装，不随包提供
[Windows SDK 与 MSVC](https://visualstudio.microsoft.com/) | DPAPI、Schannel、编译与运行库 | Microsoft 条款，使用系统组件，另装官方 VC++ x64 运行库

[Cargo 明细](LICENSES/Cargo.md)列出 Windows 目标解析的 142 个第三方包，含构建及测试工具。对应声明按内容去重，缺少单独许可文件的包查上游，MPL 组件应提供适用文件源码。Qt 安装包软件物料清单摘录见 [Base](LICENSES/qtbase-6.12.1.cdx.md) 及 [Declarative](LICENSES/qtdeclarative-6.12.1.cdx.md)，包含未部署工具。清单不构成法律意见或完整的再分发授权。
