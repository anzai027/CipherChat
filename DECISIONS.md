# CipherChat 技术决策

| 决策 | 原因与影响 |
| --- | --- |
| Windows x64、C++20、MSVC、CMake、Ninja | C++ 承担主要业务，使用课程演示平台可复现的工具链。Qt 6.8 是源码声明的最低版本，Qt 6.12 是本机验证目标。 |
| Qt Quick / QML、Qt Test | 界面和业务职责独立。v0.0 测试通过进程运行实际客户端，检查 QML 窗口启动及退出。 |
| Qt Network + TLS 1.3 | Qt 网络接口服务于客户端和服务器。后续验证实际 TLS 后端、协商版本及证书校验。 |
| Signal Protocol + Rust/C ABI | 优先用项目维护的窄 C 接口封装固定版本的 libsignal，避免业务层依赖频繁变化的上游接口。Cargo 构建 Rust 桥接。 |
| UTF-8 JSON + 4 字节大端长度 | JSON 便于课程展示。字节长度给 TCP 字节流划出消息边界。 |
| SQLite、Qt SQL、QtKeychain、libsodium、ZXing-C++ | 数据访问、凭据保护、辅助密码操作和二维码分别交给相应的成熟库，按里程碑接入。 |

Rust 桥接验证时明确错误码、句柄生命周期和缓冲区释放责任。分配方提供释放接口，Rust panic 不能越过 ABI 边界。发布范围和许可证义务在锁定 libsignal 版本时确认。

## v0.0 构建和启动

- 客户端采用 Windows GUI 构建目标，可执行文件放在构建目录根部。打开客户端时只显示应用窗口，运行说明可以使用固定的程序路径。
- CTest 使用独立进程启动实际客户端。自动测试使用离屏和软件渲染，客户端经正常的 QML 加载路径后自动退出。桌面窗口的打开与关闭另行实测。
- 本机用 Release 完成配置和构建。首次编译器探测触发 `C1902`，指定 Release 探测后成功。Debug 仍待验证。

源码位置及测试依据见 [v0.0 开发总结](docs/v0.0-summary.md)。

v0.1 采用项目自有的薄 Rust 适配层和 C ABI，将上游协议、状态序列化与 C++ 隔离。两条方案的源码依据和限制见 [v0.1 密码模块](docs/v0.1-crypto.md)。
