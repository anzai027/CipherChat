# CipherChat 1.0.0 · 课程交付候选

Windows x64 加密即时通信。支持账号、好友、私聊、20 人群、离线密文、图片和文件、加密历史及应用锁。未通过独立第三方安全审计。禁止使用真实敏感资料演示。

- **Azure 私有包**包含新版桌面。完整解压后双击 `cipherchat.exe` 默认连接已有的 Azure 服务，`local.cmd` 启动独立的本机演示。公开源码没有预置地址或信任根。[客户端说明](docs/azure-client.md) · [部署与运维](docs/AZURE.md) · [验收记录](docs/TEST_REPORT.md)
- 本分支的 [Windows 实机对比](docs/ui-redesign/index.html)可离线查看。下载源码时保留同目录的脚本、截图和录像。[设计规范](docs/ui-redesign/design-system.md) · [逐轮记录](docs/ui-redesign/iterations.md) · [验收与限制](docs/ui-redesign/acceptance.md)
- Windows 客户端单独包请完整解压，运行 `cipherchat.exe`。首次使用向管理员索取服务器地址与可信的公开证书。该包没有本机服务器或预设信任。
- 原课程便携包的教师演示请先读[单机演示](docs/DEMO_GUIDE.md)，解压运行 demo.cmd，使用 127.0.0.1 和 18443。
- [用户手册](docs/USER_GUIDE.md) · [源码构建](docs/BUILD_GUIDE.md) · [第三方声明](THIRD_PARTY_NOTICES.md) · [安全限制](SECURITY.md)
- 源码包另含[课程素材](docs/course-project/README.md)与[历史测试](docs/TEST_REPORT.md)。

以下保留早期开发记录，仅供历史核对。当前操作以以上指南为准。

# CipherChat

CipherChat 是面向 Windows x64 的 C++ 桌面聊天课程项目。v0.4 开发分支使用 Signal 加密正文，使用 TLS 1.3 连接服务器。[双设备启动与身份核验](docs/v0.4-acceptance.md) · [实际构建与测试](docs/TEST_REPORT.md)

## v0.0 基线构建示例

准备 MSVC x64 及 Windows SDK、CMake 3.22 或更新版本、Ninja，以及 Qt 6.9 或更新版本的 Windows MSVC x64 套件。优先用 Qt 6.12，安装时选 **MSVC 2022 64-bit** 套件。套件的名称对应 Qt 预编译包使用的工具集，可搭配本项目验证所用的较新 MSVC 链接器。用 Qt 官方安装器时，可选择自己有写入权限的目录。 [Qt 安装说明](https://doc.qt.io/qt-6.12/get-and-install-qt.html) · [Microsoft ABI 兼容说明](https://learn.microsoft.com/en-us/cpp/porting/binary-compat-2015-2017)

从开始菜单打开 Visual Studio 的 **x64 Native Tools Command Prompt**，再输入 `pwsh -NoProfile`。进入项目根目录，将 `$qt` 改成实际套件的目录，即包含 `bin` 和 `lib` 的那一级。

```powershell
$qt = (Resolve-Path '.\build\sdk').Path
cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build/windows
ctest --test-dir build/windows --output-on-failure --no-tests=error
$env:Path = "$qt/bin;$env:Path"
& .\build\windows\cipherchat.exe
```

以上 `$qt` 指向本机验证时解压的 Qt 套件。如果你使用了 Qt 安装器，将这一行改为实际套件路径，例如 `$qt = 'C:/Qt/6.12.1/msvc2022_64'`。

程序会打开标题为 CipherChat 的窗口，用关闭按钮退出。CTest 会启动同一个程序，使用离屏模式加载 QML 并自动退出。Qt Test 校验进程正常退出和返回码。默认启用测试，构建产物在 `build/`。本机的版本和运行结果见 [验证记录](DEPENDENCIES.md#构建和测试结果)。

## 项目资料

| 文件 | 内容 |
| --- | --- |
| [课程任务书](理论课期末课程项目.pdf)、[项目介绍](项目介绍.md) | 原始资料 |
| [REQUIREMENTS.md](REQUIREMENTS.md)、[ROADMAP.md](ROADMAP.md) | 验收条件和实施顺序 |
| [ARCHITECTURE.md](ARCHITECTURE.md)、[DECISIONS.md](DECISIONS.md) | 模块职责及技术选择 |
| [SECURITY.md](SECURITY.md)、[DEPENDENCIES.md](DEPENDENCIES.md) | 安全设计、依赖依据和本机验证记录 |
| [AGENTS.md](AGENTS.md) | 开发和协作约定 |
| [v0.0 开发总结与验收](docs/v0.0-summary.md) | 核心源码位置、设计理由、实际测试及课程报告素材 |

## v0.1 密码协议验证

此版本在 Windows x64 上另行构建密码测试程序。默认构建还需要 Rust 1.98.1 MSVC 和 protoc。检出旧版 v0.1 后，只复跑当时的窗口时可传入 `-DCIPHERCHAT_CRYPTO=OFF`。详见[密码模块说明](docs/v0.1-crypto.md)和[构建与验收记录](docs/TEST_REPORT.md)。

课程报告与 PPT 可从 [v0.1 十二问总结](docs/v0.1-summary.md) 查找代码、测试结果和演示步骤。

## v0.2 本机通信

独立 Qt Quick 网络客户端、TLS 1.3 服务器和三客户端自动化验收见[测试报告](docs/TEST_REPORT.md#v02-网络验收)。服务器可读测试正文，尚未接入端到端加密。

## v0.4 Signal 私聊

正式桌面的启动、两台设备的独立状态目录、安全号码核验及截图见[本机验收](docs/v0.4-acceptance.md)。首次运行请为每个测试客户端指定单独的设备目录。

课程报告和 PPT 可从 [v0.4 十二问总结](docs/v0.4-summary.md) 查找变更清单、核心源码、设计理由、实测数据和演示步骤。

## v0.5 账号与可靠消息

开发分支增加本机账号、好友、离线密文队列、加密历史及人工设备恢复。正式客户端需要注册或登录。Windows 构建额外依赖固定的 libsodium 1.0.22 MSVC SDK。[启动与操作步骤](docs/v0.5-acceptance.md) · [数据库设计和依赖](docs/v0.5-design.md)

课程报告和 PPT 可从 [v0.5 十二问总结](docs/v0.5-summary.md) 查找完整文件清单、核心源码、消息流转、设计依据和实测数据。
