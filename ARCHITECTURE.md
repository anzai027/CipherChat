# CipherChat 架构

## 目录与模块

| 路径 | 职责 | v0.0 |
| --- | --- | --- |
| `src/client/` | QML 界面、C++ 启动及后续会话控制 | 有启动程序与窗口 |
| `tests/` | Qt Test 与 CTest 集成 | 有应用启动测试 |
| `src/server/` | 接入、在线名单、身份公钥分发、消息路由 | 规划 |
| `src/protocol/` | 客户端和服务端共用的分帧、JSON 校验和消息类型 | 规划 |
| `src/crypto/` | 客户端密码接口与 Rust 桥接 | 规划 |
| `src/storage/` | SQLite 持久化与凭据存取，客户端和服务端分别持有数据 | 规划 |

在对应功能开始时创建规划目录。QML 调用客户端的 C++ 接口。客户端和服务器共同使用协议模块，分别管理各自的数据库连接。客户端独占端到端解密能力，服务器只读取用于校验、投递和存储的必要信息。

## 后续数据流

1. 发送者在客户端输入正文，C++ 调用密码模块得到密文。
2. 客户端将密文和路由字段放入 JSON，以长度前缀分帧，经 TLS 1.3 连接发送。
3. 服务器从自己的 TLS 连接收到请求，校验路由信息，把密文转给接收者。
4. 接收者客户端解密并验证消息，再把正文交给界面显示。

TCP 提供一串连续字节。一条消息可能分几次收到，也可能一次收到多条。规划的格式是 4 字节无符号大端长度，随后是对应长度的 UTF-8 JSON。长度按字节计，只计算 JSON 负载。协议模块根据长度取出完整消息，并在分配缓冲前校验长度。具体上限、错误包行为和协议字段将在分帧测试中确定。

## v0.1 实现

独立测试程序通过 CryptoEngine 调用 Rust 动态库。Qt Quick 客户端仍可独立运行。[模块、数据流与信任边界](docs/v0.1-crypto.md)

## v0.2 本地网络实现

独立的 chat_server 在 IPv4 回环地址上监听。chat_client 用 Qt Quick 展示在线收件人、正文及发送状态。每个客户端独享一个 QSslSocket，由 Qt 事件循环驱动握手、读取和超时。窗口线程无需阻塞等待网络。

| 核心类型 | 代码 | 职责 |
|---|---|---|
| Message、Protocol | src/network/protocol.cpp | 表示带类型的消息，编码和逐帧解析字节 |
| ChatClient | src/network/client.cpp | 验证服务端证书，管理连接、登录、待确认请求和失败通知 |
| ChatServer | src/network/server.cpp | 配置 TLS 1.3、服务器证书与握手时限，接收已加密的连接 |
| ClientSession | src/network/server.cpp | 每个连接独占昵称、读缓冲、登录时限和最后一个发送编号 |
| MessageRouter | src/network/server.cpp | 维护在线表，校验请求，只给指定收件人转发私聊 |

窗口 → ChatClient → Protocol → TLS → ClientSession → MessageRouter → 收件人的 TLS 连接 → ChatClient → 窗口。服务器根据登录连接填写发送者，向发件人返回服务器确认（ACK）。**本阶段服务器可读测试正文，尚未接入端到端加密（E2EE）。** v0.1 的 CryptoEngine 继续独立验证。字段、上限和错误处理见[协议说明](docs/PROTOCOL.md)。Qt 接口依据 [QSslServer](https://doc.qt.io/qt-6/qsslserver.html) 和 [QSslSocket](https://doc.qt.io/qt-6/qsslsocket.html)。
