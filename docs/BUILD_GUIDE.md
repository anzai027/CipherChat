# 从源码构建 Windows x64

解压到短路径。在 Visual Studio x64 开发命令提示符进入源码根目录。实测 VS 2026 Community 18.9.2、MSVC 19.51.36256.0、C++20、CMake 4.3.3、Ninja 1.13.2、Python 3.14、protoc 26.1、OpenSSL 3.5.7。安装桌面 C++ 工作负载、Windows SDK、Git、[Rustup](https://rustup.rs/)、[CMake](https://cmake.org/download/)、[Ninja](https://ninja-build.org/)、[协议编译器](https://github.com/protocolbuffers/protobuf/releases/tag/v26.1) 并使命令可从 PATH 调用。证书脚本需要 Python 和 OpenSSL 命令行。

1. 从 [Qt](https://www.qt.io/download) 安装 6.12.1 MSVC x64，含 Quick Controls、Dialogs、SQL、Test、windeployqt。使 build\sdk 指向套件根目录，下面有 bin、lib、qml、plugins。
2. 下载官方 libsodium 1.0.22 MSVC 开发包解压到 build\libsodium-1.0.22，使 libsodium\x64\Release\v143\dynamic 下含 DLL 和导入库。按 [依赖说明](../DEPENDENCIES.md) 最后一组命令构建 ZXing 2.3.0 到 build\qr-sdk。
3. 三个依赖也可以放在外部同一目录，用 CIPHERCHAT_DEPS 指向该目录。PROTOC 可指定 protoc.exe 完整路径。首次 Cargo 解析需要访问官方 Git 仓库和 crates.io，版本锁在 src/crypto/rust/Cargo.lock。

~~~bat
rustup toolchain install 1.98.1-x86_64-pc-windows-msvc
scripts\release.cmd
scripts\portable.cmd
~~~

第一条用于缺少工具链时安装。第二条配置全新 build\course 并串行执行 30 项测试，已有目录会停下，请另解压一份源码。第三条调用 [Qt Windows 部署工具](https://doc.qt.io/qt-6/windows-deployment.html)，输出 build\CipherChat-1.0.0.zip，目标目录已存在时拒绝覆盖。使用可替换 Qt 动态库，未附 VC 运行库。选择便携版，未安装 Inno Setup 或 NSIS。无签名，无注册表卸载器。构建机复用已下载的依赖源码和 SDK，未验证全新电脑联网安装。

## 仅打包 Windows 客户端

在已完成 Release 构建和回归的同一份源码里，用 PowerShell 7 执行 `./scripts/desktop-package.ps1 -Build build/course`。默认生成 build/desktop-premium/CipherChat-Windows-x64.zip。可用 `-Name` 指定新的英文目录名。目标已存在时拒绝覆盖。打包脚本只接受启用 Signal 且不带内置证书的全新 Release 构建，使用现有 Qt 开发套件和 Python 标准库。用户电脑仍需安装微软 64 位 Visual C++ 运行库。

桌面实测用例和窗口尺寸矩阵见[桌面验收](ui-redesign/acceptance.md)。文件名和截图编号按实际运行结果记录。大体积原图放在本机 build 下。

## 私有部署的可选 CA

已有 Azure 小范围课程部署。需要新版桌面直连云端时，请使用[私有打包流程](AZURE.md#windows-打包与测试)，将实际地址、证书和成品放在仓库外。常规源码构建默认 CIPHERCHAT_CA 为空，不自动信任本地测试证书。为不同环境使用独立构建目录。配置 CMake 时在原参数后附加 `"-DCIPHERCHAT_CA:FILEPATH=$env:CLIENT_CA"`，其中 CLIENT_CA 由本机提供，指向已核对指纹的单张标准 PEM 格式公开 CA 证书。用 `-DCIPHERCHAT_CA:FILEPATH=` 清除缓存选项。不要把环境值、证书或私有地址写入版本控制。生产构建不能使用 scripts/certs.py 生成的临时根。

配置时 OpenSSL 检查基本约束并输出单张证书，Qt 资源路径为 `:/trust/ca.pem`。构建参数仍会保留在本地 CMake 缓存。详情见 [Qt 资源](https://doc.qt.io/qt-6/qt-add-resources.html) 和 [Qt TLS](https://doc.qt.io/qt-6/qsslsocket.html)。
