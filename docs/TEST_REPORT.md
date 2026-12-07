# v0.1 Windows 密码协议验收记录

## 环境与构建

2026-12-07，Windows 11 x64，MSVC 19.51.36256，Qt / Qt Test 6.12.1，CMake / CTest 4.3.3，Ninja 1.13.2。构建使用 Release。Rust 1.98.1 MSVC 与原有默认 GNU 1.95.0 共存。本机使用已有的 protoc 26.1，路径来自 MATLAB 安装目录；其他机器可将参数指向自己的 protoc.exe。

先验证 v0.0。运行 `ctest --test-dir build/windows --output-on-failure --no-tests=error`，1/1 通过，耗时 0.15 秒。基线提交为 `0e93ef2`。

以下命令在项目根目录运行。使用 Visual Studio 的 x64 Native Tools Command Prompt，再输入 `pwsh -NoProfile`，以继承 MSVC 编译环境。首次获取源码和 Cargo 依赖需要联网。

```powershell
$env:Path = "$env:USERPROFILE/.cargo/bin;$env:Path"
$qt = (Resolve-Path build/sdk).Path
$env:PROTOC = 'C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_NET_GIT_FETCH_WITH_CLI = 'true'
rustup toolchain install 1.98.1-x86_64-pc-windows-msvc --profile minimal
git clone --depth 1 --branch v0.109.1 https://github.com/signalapp/libsignal.git build/libsignal
git -C build/libsignal rev-parse HEAD
cargo +1.98.1-x86_64-pc-windows-msvc build --manifest-path build/libsignal/Cargo.toml -p libsignal-protocol --release --locked
```

独立上游构建退出码 0，Cargo 报告 6 分钟。检出的完整提交和项目固定值一致。上游 Cargo.lock 的本机文件 SHA-256 为 `DE0F4BB4E3BD6F04C5F7430D5B8E773BA9DDA8E09D23F77DAAB5652073CA186D`。

```powershell
$env:CARGO_HOME = Join-Path $PWD 'build/registry'
cmake -S . -B build/v01 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=$qt" "-DPROTOC=$env:PROTOC"
cmake --build build/v01
ctest --test-dir build/v01 --output-on-failure --no-tests=error
```

本机先在项目专用缓存下载锁定依赖，随后设置 `CARGO_NET_OFFLINE=true` 复跑上述配置、构建及测试。CMake 调用 Cargo 时显式传入 `--target x86_64-pc-windows-msvc --release --locked`。全新机器须先填充依赖缓存再启用离线模式。只构建密码测试入口可执行 `cmake --build build/v01 --target crypto_test`。

## 已执行的测试

| 入口 | 实际结果 |
| --- | --- |
| cipherchat.startup | 原有 Qt Quick 客户端启动并退出，通过 |
| Crypto::exchange | 首条预密钥消息还原含零字节的内容，Bob 回复，同批 5 条按 4、0、3、1、2 顺序送达，逐条内容匹配 |
| Crypto::tamper | 中途修改首条密文被拒绝，输出为空；随后原件成功，重复投递返回 Duplicate |
| Crypto::identity | 用另一客户端的真实身份键替换已固定身份被拒绝，冒用同一地址的预密钥包也被拒绝，原会话继续工作 |
| Crypto::recovery | 销毁两个引擎并从内存快照重建，旧消息仍被拒绝，新消息双向成功 |
| tests::boundaries | 空输出指针、空输入配非零长度、超限长度、无效角色均被拒绝；循环创建和销毁 8 次，重复清理已清空的输出安全；注入 panic 后返回内部错误并停用引擎 |
| state::tests::protocol_evidence | 首条带 Kyber 编号和封装密文，Bob 成功解密；同一发送者的 DH 棘轮公钥变化；两端官方 SPQR 状态中的 current_epoch 均超过初始值 |

最终 build/v01 配置、构建、CTest 的退出码均为 0。CTest 3/3 通过，耗时 19.26 秒，其中包含 Rust 测试编译。Qt Test 的明细为 4 个业务用例和 2 个框架生命周期项，共 6 passed、0 failed、0 skipped。Rust 测试为 2 passed、0 failed。两种统计口径均不同于 CTest 注册入口数。

本机 Qt Test 明细由以下命令生成，退出码 0。构建目录下的日志为本机证据，不进入版本库。

```powershell
$env:Path = "$PWD/build/v01/cargo/x86_64-pc-windows-msvc/release;$qt/bin;$env:Path"
$p = Start-Process ./build/v01/crypto_test.exe -ArgumentList '-o','build/v01/Testing/Temporary/crypto-qt.txt,txt' -WindowStyle Hidden -Wait -PassThru
$p.ExitCode
Get-Content build/v01/Testing/Temporary/crypto-qt.txt
```

## 遇到的问题

- rustup 初次下载返回 `tls handshake eof`。系统 curl 对官方 HTTPS 端点返回 200。仅在安装进程设置 `RUSTUP_USE_CURL=1` 后安装成功。rustup 同时执行了自身更新流程。默认 Rust 仍为 1.95.0 GNU。
- 完整上游工作区解析 BoringSSL 时长时间占用 Cargo 缓存锁。项目独立缓存使桥接构建可同时进行。早期探针在添加直接依赖 zeroize 前启动，出现 E0432/E0599。最终清单显式声明 zeroize。
- 首轮 C++ 用例通过，Rust 专项测试编译报 E0603。SPQR 的 proto 模块仅在官方 test-utils 特性下公开。已在测试依赖开启该特性，运行时库保持默认特性。
- Qt 配置提示缺少可选 Vulkan 头文件，启动回归通过。Windows Debug、其他平台和跨版本快照迁移尚未验证。

协议版本、两种桥接方式的比较、代码位置和安全边界见[集成说明](v0.1-crypto.md)。

## 独立目录复跑

将上述三条 CMake / CTest 命令的构建目录改为全新的 `build/v01-final`，复用已下载的源码包缓存。新目录有独立的 Cargo target、CMake 缓存和 C++ 产物。Ninja 完成 35 步，配置、构建和测试均返回 0。CTest 共 3/3 通过，耗时 15.26 秒。启动、密码、Rust 三个入口分别耗时 0.19、0.14、14.84 秒。

总结阶段在同一 build/v01-final 目录重新配置、增量构建并运行全部测试，退出码 0。三个入口分别用时 0.13、0.12、2.55 秒，CTest 共 3/3 通过，耗时 2.82 秒。

## v0.2 网络验收

2026-12-07，Windows x64、MSVC、Qt 6.12.1、Release、Ninja。沿用 v0.1 已验证的构建目录和离线 Cargo 缓存。证书生成使用本机 Python 3 和 OpenSSL 3.5.7。完整测试要求允许本机回环 TCP 连接。

在项目根目录的 Visual Studio x64 开发命令提示符执行以下命令。本次由本地 build/verify.cmd v01-final 顺序执行配置、构建与 CTest；build 目录的辅助文件不随源码提交。

```bat
set "CARGO_HOME=%CD%\build\registry"
set "CARGO_NET_OFFLINE=true"
set "PATH=%USERPROFILE%\.cargo\bin;%PATH%"
cmake -S . -B build/v01-final -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=%CD%\build\sdk" "-DPROTOC=C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe"
cmake --build build/v01-final
ctest --test-dir build/v01-final --output-on-failure --no-tests=error
```

最终退出码 0，4/4 通过，总计 8.96 秒。启动回归 0.09 秒，密码模块 0.03 秒，Rust FFI 0.40 秒，网络集成 8.39 秒。

| 用例（tests/network.cpp） | 实际验证 |
|---|---|
| frames | 逐字节分片、同一缓冲的连续帧、零长、超长、损坏 JSON、数组根节点 |
| routing | 单独服务器进程，三个客户端对象建立独立 TLS 连接。18 条私聊包含中文、8100 字节正文和 16 条连续编号消息；逐条比较内容和 ACK，第三方收到 0 条。重复昵称、离线和断开后发送均失败 |
| windows | 三个真实 chat_client 进程离屏加载窗口，以三个昵称上线；观察者确认三个窗口退出后在线表恢复 |
| certificateErrors | 使用错误 CA 或不匹配证书名称的连接均在登录前失败 |
| timeout | TCP 服务接收连接但不完成 TLS 握手，客户端返回 connection_timeout |

首次生成证书时本机 OpenSSL 缺少默认 openssl.cnf，已改为脚本提供最小请求配置。最初沙箱内网络测试失败，本机回环探针返回 WinError 10013。获准在沙箱外复跑后通过。未修改防火墙或系统信任库。

### 手动操作

在项目根目录的 PowerShell 运行。脚本要求新的目录名。测试 CA 有效期 7 天，服务器证书 6 天。私钥仅用于本地测试，客户端只加载公开的 ca.pem。

```powershell
$env:Path = "$PWD\build\sdk\bin;$env:Path"
python scripts/certs.py build/demo-certs
.\build\v01-final\chat_server.exe build/demo-certs/server.pem build/demo-certs/server.key 9443
```

保留服务器窗口。在另一 PowerShell 执行以下命令，分别打开三个客户端。

```powershell
$env:Path = "$PWD\build\sdk\bin;$env:Path"
foreach ($name in 'Alice','Bob','Eve') {
    Start-Process .\build\v01-final\chat_client.exe -ArgumentList "localhost 9443 build/demo-certs/ca.pem $name"
}
```

Alice 选 Bob 后发送中文。Bob 应看到来自 Alice 的正文，Eve 看不到，Alice 看到确认编号。关闭 Bob，另两个窗口应刷新收件人列表。再开一个名为 Alice 的窗口，可看到 duplicate_name。结束后关闭窗口，在服务器终端按 Ctrl+C。

限制：临时昵称没有持久身份认证。ACK 只确认服务器已排队转发。异常断开可能造成投递结果未知。未对 WAN、长期静默掉线、生产证书轮换或满队列压力进行验证。下一阶段用 libsignal 密文和公开预密钥材料替换测试正文，并复验三方隔离。
