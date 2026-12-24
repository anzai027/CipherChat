# CipherChat 依赖与验证

## Azure 服务端构建

在本地 Ubuntu 24.04 x86-64 环境使用 GCC 13.3、CMake 3.28.3、Ninja 1.11.1、protoc 3.21.12、Rust 1.98.1 和已锁定的 libsignal 提交。Windows 客户端保持 Qt 6.12.1 和 libsodium 1.0.22。Linux 运行库来自 Ubuntu 的签名仓库，接收该发行版的安全修复。实测版本如下。

| Linux 运行库 | 用途与来源 |
| --- | --- |
| Qt 6.4.2+dfsg-21.1build5 | Core、Network、Sql、SQLite 驱动，动态链接。Qt 基础模块可按 LGPLv3 等条款使用，核对发行包的 copyright。[Ubuntu Qt](https://packages.ubuntu.com/noble/qt6-base-dev) · [QSslServer 自 Qt 6.4 提供](https://doc.qt.io/qt-6/qsslserver.html) |
| libsodium 1.0.18-1ubuntu0.24.04.1 | 账号校验等现有接口，ISC 许可。[官方源码](https://github.com/jedisct1/libsodium) |
| OpenSSL 3.0.13-0ubuntu3.18 | Qt 的 TLS 后端和服务器密钥工具，Apache-2.0。[OpenSSL](https://openssl-library.org/) |

签发使用 Windows PowerShell 7.5 及以上版本中的 [.NET 签名请求接口](https://learn.microsoft.com/en-us/dotnet/api/system.security.cryptography.x509certificates.certificaterequest.loadsigningrequestpem?view=net-9.0)与当前用户数据保护。工具链来源、安装命令和已验证版本见[运维说明](docs/AZURE.md)和[测试记录](docs/TEST_REPORT.md)。下文保留各历史阶段的环境。

## 版本和兼容性

| 依赖 | 兼容依据及接入状态 |
| --- | --- |
| MSVC、Windows SDK | 目标为 Windows x64、C++20。Qt 6.12 的 Windows 文档列出 MSVC 2022 与 2026。Microsoft 要求使用至少与最新输入二进制同样新的链接器和运行库，启用全程序优化的产物另受工具集版本限制。 [Qt Windows 文档](https://doc.qt.io/qt-6.12/windows-building.html) · [Microsoft ABI 文档](https://learn.microsoft.com/en-us/cpp/porting/binary-compat-2015-2017) |
| CMake、Ninja、Git | CMake 最低 3.22，CTest 使用该版本新增的 `ENVIRONMENT_MODIFICATION`。Ninja 构建 C++，Git 保存源码。 [CTest 文档](https://cmake.org/cmake/help/v3.22/prop_test/ENVIRONMENT_MODIFICATION.html) |
| Qt Core、Gui、Quick、QML、Qt Test | v0.0 使用 `Qt6::Quick` 和 `Qt6::Test`，其余 Qt 模块依赖由 Qt 的 CMake 目标传入。Qt 6.8 文档包含 `qt_add_qml_module` 和 `QQmlApplicationEngine::loadFromModule`，后者自 6.5 引入。6.8 是构建文件最低版本，Qt 6.12 是 Windows 验证线。 [Qt Quick 构建示例](https://doc.qt.io/qt-6.8/cmake-build-qml-application.html) · [QML 引擎](https://doc.qt.io/qt-6.8/qqmlapplicationengine.html) · [Qt Test](https://doc.qt.io/qt-6.12/qttest-index.html) |
| Qt Network、TLS 1.3、OpenSSL 3 | `QSslServer` 自 Qt 6.4 引入，客户端可用 `QSslSocket`，`QSsl::TlsV1_3` 可指定版本。Qt 官方安装器构建的 OpenSSL 后端需要 OpenSSL 3。后续验证 Qt 实际加载的后端、OpenSSL 版本、TLS 版本和证书校验。 [QSslServer](https://doc.qt.io/qt-6.12/qsslserver.html) · [协议枚举](https://doc.qt.io/qt-6.12/qssl.html) · [Qt TLS 后端](https://doc.qt.io/qt-6.12/ssl.html) |
| Rust、Cargo、libsignal | Rust 将 `x86_64-pc-windows-msvc` 列为带工具链的一级目标。Signal 的主分支清单列出 Rust 1.93.1 为最低版本，具体要求以选中的标签或提交为准。上游说明外部使用不受支持，连同 C 桥接层在内的接口可能变动。接入时核查该提交的 Clang/libclang、Make、protoc、Python、Cargo 配置及 AGPL-3.0-only 许可。 [Rust 平台说明](https://doc.rust-lang.org/rustc/platform-support/windows-msvc.html) · [libsignal README](https://github.com/signalapp/libsignal) · [上游工作区清单](https://github.com/signalapp/libsignal/blob/main/Cargo.toml) |
| libsodium | 官方为 Windows x64 提供 MSVC 预编译包并说明其 `/MT` 运行库设置。接入时固定发布版本、核对链接方式与运行库。 [libsodium 安装说明](https://doc.libsodium.org/installation) |
| Qt SQL、SQLite | `Qt6::Sql` 提供访问接口，`QSQLITE` 驱动使用 SQLite 3。后续以应用内实际加载的插件及 `SELECT sqlite_version()` 为准。 [Qt SQL 驱动](https://doc.qt.io/qt-6.12/sql-driver.html) |
| QtKeychain | 0.12 起支持 Qt 6，Windows 默认使用凭据存储。后续固定版本并验证 Windows 下对测试凭据的写入、读取和删除。 [QtKeychain 上游](https://github.com/frankosterfeld/qtkeychain) |
| ZXing-C++ | 上游说明库实现使用 C++20，构建需要 CMake 3.21 或更新版本，3.0 起默认写入后端为 Zint。后续固定版本、后端与构建选项，验证二维码编码和解码。 [ZXing-C++ 上游](https://github.com/zxing-cpp/zxing-cpp) |

## 本机环境（2026 年 12 月 7 日）

| 项目 | 检查结果 |
| --- | --- |
| Windows | Windows 11 x64，26H2，OS Build 26300.9974 |
| Visual Studio | Community 2026 18.9.2，MSVC 19.51.36256，工具集 14.51.36231，Windows SDK 10.0.26100.0 |
| CMake / CTest / Ninja | 4.3.3 / 4.3.3 / 1.13.2 |
| Git | 2.54.0.windows.1。项目目录已有 Git 仓库，当前为尚无提交的 `master`，无远程地址。 |
| Rust / Cargo | 1.95.0 / 1.95.0。通过 `%USERPROFILE%\.cargo\bin` 找到。Rustup 当前只有 `x86_64-pc-windows-gnu` 工具链，后续须另外准备所选版本的 `x86_64-pc-windows-msvc`。 |
| OpenSSL / SQLite / Python | PATH 上分别检测到 3.5.7 / 3.53.2 / 3.14.7。前两项是独立命令行程序的版本，Qt 加载的 TLS 后端及 SQLite 驱动版本留待集成测试。 |
| Qt | 首次检查未找到开发套件。随后从 Qt 官方仓库获取 Qt Base 和 Qt Declarative 6.12.1 的 MSVC x64 包，用 Qt 发布的 SHA-256 值核对后解压到 `build/sdk/`。该目录由 Git 忽略。 [Qt 官方套件目录](https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6121/qt6_6121_msvc2022_64/) |

首次配置遇到两个问题。普通 PowerShell 中找不到 `cl.exe`，通过 Visual Studio 的 x64 开发环境解决。CMake 初次编译器探测以带调试信息的配置触发 `C1902`（程序数据库管理器版本不匹配），对 v0.0 使用 Release 探测后通过。调试构建待单独验证。随后 CMake 找不到 Qt 开发包，使用 Qt 官方的 Windows MSVC x64 预编译包补齐。

后续仍需验证 libsignal 的固定版本、Rust/C ABI 链接与所有权、Qt TLS 插件、Qt SQL 的 SQLite 驱动、凭据存读删以及二维码往返。libsodium、QtKeychain、ZXing-C++、libsignal 当前均未接入 CMake。

后续可从 libsignal v0.109.1、libsodium 1.0.22-stable 和 QtKeychain 0.18.0 开始验证，以实际构建和测试确定锁定版本。ZXing-C++ v3.2.1 的上游发布说明提示存在回归，选择版本前重新检查修复并用项目样本测试二维码读写。 [libsignal 发布](https://github.com/signalapp/libsignal/releases/tag/v0.109.1) · [libsodium 版本](https://doc.libsodium.org/doc) · [QtKeychain 发布](https://github.com/frankosterfeld/qtkeychain/releases) · [ZXing-C++ 发布](https://github.com/zxing-cpp/zxing-cpp/releases/tag/v3.2.1)

## 构建和测试结果

按 [README](README.md#构建与运行) 中的命令，以 MSVC x64 配置和构建 Release。实际编译参数含 `-std:c++20`、`/utf-8` 和 `-MD`。CMake 报告缺少可选的 Vulkan 头文件，Qt Quick 启动及测试已通过。

| 检查 | 预期 | 实际 |
| --- | --- | --- |
| `cmake --build build/windows` | 生成客户端和 Qt Test 程序 | 成功，生成 `cipherchat.exe` 和 `cipherchat_test.exe` |
| `ctest --test-dir build/windows --output-on-failure --no-tests=error` | 从真实客户端加载 QML，检测到窗口并正常退出 | `cipherchat.startup` 通过，1/1，失败 0 项 |
| 启动 Windows 客户端并关闭主窗口 | 窗口标题为 CipherChat，关闭后返回 0 | 检测到标题 CipherChat，关闭后退出码为 0 |
| `cmake --build build/windows --target cipherchat_qmllint` | QML 静态检查成功 | 通过 |
| 将 `CIPHERCHAT_EXE` 指向不存在的程序，直接运行 Qt Test | `loadsWindow()` 报启动失败 | 按预期失败，系统报告找不到指定文件 |

用 `cmake --build build/windows --clean-first` 清理并重建后，CTest 仍为 1/1 通过，单项耗时 0.23 秒。CTest 日志位于 `build/windows/Testing/Temporary/LastTest.log`，同目录还有 Qt Test 的正常与失败验证日志。

当前密码模块的版本、许可证、上游锁文件与项目锁文件的区别见 [v0.1 集成记录](docs/v0.1-crypto.md)。

## v0.4 新增使用的系统组件

- Qt 6.12.1 的 Qt SQL / QSQLITE 用于服务端公开目录。前端沿用 Qt Quick，TLS 沿用 Qt Network。设备状态使用 Windows SDK 的 Crypt32.lib 和当前用户范围 DPAPI，不依赖额外密钥服务。该取舍与本阶段的 Windows x64 平台有关，移植时需要替换 Vault 后端。
- Signal 会话继续使用原已锁定的 Rust FFI 库。登录证明使用同一官方库的签名和验签，显示号码使用 Fingerprint::new。服务器公钥目录和会话状态不使用自写密码算法。
## v0.5 账号和加密历史依赖

正式 Windows x64 构建使用 libsodium 1.0.22 的官方 MSVC x64 Release v143 动态库。CMake 从 `CIPHERCHAT_SODIUM_ROOT` 查找头文件、导入库和运行时 DLL，默认使用 `build/libsodium-1.0.22/libsodium`。官方发布 ZIP 的 SHA-256 为 `3e03a726fac4bc09cb61d8f29d658ef7a5eca0811de59082130414f7ca2e4279`，本机下载后核对相符。许可证为 ISC。已实测 Argon2id 及 XChaCha20-Poly1305。现有 Windows DPAPI 负责保护历史随机密钥和 Signal 快照，SQLite 使用 Qt 自带的 QSQLITE。未引入 SQLCipher。[发布包](https://github.com/jedisct1/libsodium/releases/tag/1.0.22-RELEASE) · [实现与验证](docs/v0.5-design.md)

## v0.7.0 二维码依赖

[ZXing-C++ v2.3.0](https://github.com/zxing-cpp/zxing-cpp/tree/d6068bcebeb8fd9f0d35a99b00d202be86a14dbe)，Apache-2.0。使用 OLD 写入后端，无需 libzint。正式分发应随包保留许可证及适用声明。旧版依赖调查状态仅供历史参考。Windows x64 的 MSVC Release 实测二维码读写通过。官方 zip SHA256 为 89B70F6175C6347D72BDC72722D643C0F461DC8A0D9BBC4C927A240B32B706F2，tar 解压时 libzint 链接报错，本次构建未使用该后端。推荐使用完整 Git checkout。

```bat
git clone --depth 1 --branch v2.3.0 https://github.com/zxing-cpp/zxing-cpp.git build/zxing-2.3
cmake -S build/zxing-2.3 -B build/qr-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DZXING_WRITERS=OLD -DZXING_EXAMPLES=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_INSTALL_PREFIX=build/qr-sdk
cmake --build build/qr-build -j 6
cmake --install build/qr-build
```

独立构建使用 CIPHERCHAT_DEPS 指向含 qr-sdk 的原始 build 目录，或显式指定 ZXing_DIR。
