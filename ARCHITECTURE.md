# CipherChat 架构

## Azure 部署分支

Windows 客户端把私聊和群聊正文交给原 Signal 会话加密，通过 TLS 1.3（传输层安全协议）连接虚拟机。Azure 将公网地址映射到网卡的私有 IPv4。网络安全组和 Ubuntu 防火墙共同限定来源。`chat_server` 在单个私有地址的 18443 端口同时处理账号、密文路由和加密附件，数据库没有网络监听端口。

`CIPHERCHAT_SERVER_ONLY=ON` 只构建 Linux 服务端。群消息上下文的编码校验从 Windows 设备实现移到 `src/crypto/context.cpp`，格式不变。服务端仅使用所需的公开验证等接口，不链接 Windows 设备密钥库。Linux 使用常规文件检查、文件同步、不覆盖的同目录重命名和目录同步来发布附件，Windows 沿用原生写盘操作。客户端、服务和数据目录的边界见[部署说明](docs/AZURE.md)。

## v0.0 目录规划

| 路径 | 职责 | v0.0 |
| --- | --- | --- |
| `src/client/` | QML 界面、C++ 启动及后续会话控制 | 有启动程序与窗口 |
| `tests/` | Qt Test 与 CTest 集成 | 有应用启动测试 |
| `src/server/` | 接入、在线名单、身份公钥分发、消息路由 | 规划 |
| `src/protocol/` | 客户端和服务端共用的分帧、JSON 校验和消息类型 | 规划 |
| `src/crypto/` | 客户端密码接口与 Rust 桥接 | 规划 |
| `src/storage/` | SQLite 持久化与凭据存取，客户端和服务端分别持有数据 | 规划 |

在对应功能开始时创建规划目录。QML 调用客户端的 C++ 接口。客户端和服务器共同使用协议模块，分别管理各自的数据库连接。客户端独占端到端解密能力，服务器只读取用于校验、投递和存储的必要信息。

## v0.0 设计的数据流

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

## v0.4 设备、会话与消息路径

正式入口是 window.cpp → Panel → Messenger。Panel 用 Qt 信号跨线程传递事件，将网络和密码操作交给一个专用工作线程。每个设备按顺序推进棘轮。QML 仅显示状态。正式服务器由 listen.cpp 选择 SecureRouter，原昵称明文路由留在 tls_test_server 基准程序中。

```mermaid
sequenceDiagram
    participant A as Alice 桌面设备
    participant V as Alice 本地受保护存储
    participant S as TLS 服务器与公钥目录
    participant B as Bob 桌面设备
    A->>S: 校验证书并证明设备身份
    B->>S: 上传公开预密钥
    A->>S: 按设备和请求编号领取 Bob 的公钥包
    S-->>A: SQLite 事务选定的一次性公钥包
    A->>A: 检查固定公钥，调用 libsignal 加密正文及上下文
    A->>V: 原子保存棘轮和待发送密文
    A->>S: 收件设备、消息编号、密文
    S->>B: 已认证的发件设备、消息编号、密文
    S-->>A: 已接受转发
    B->>B: 检查身份，解密，核对内外编号及设备，保存状态和回执
    B->>S: 加密的解密回执
    S->>A: 转发回执密文
    A->>V: 核对并移除对应发件箱记录
    A->>A: 显示对方设备已解密
```

Device 在 Windows 用户范围的 DPAPI 文件中同时保存账号标识、设备号、身份、每个对端的信任和会话记录、发件箱及最近回执。发送失败可以重发原密文。收到重复密文时，最近 128 条已处理消息可重发既有回执。显示模型最多保留 512 条，优先移出已处理记录。尚待处理的发送占满容量时显示错误。持久发件箱上限为 128 条。没有实现普通聊天历史的磁盘存档。

| 核心代码 | 职责 |
| --- | --- |
| src/crypto/rust/src/state.rs、lib.rs | 官方 libsignal 数据类型、按设备切换会话、签名预密钥、一份常规一次性密钥配一份 Kyber 密钥、安全号码及登录签名 |
| src/crypto/device.cpp、vault.cpp | 持久身份、一次写入保存相关状态、上下文检查、回执、磁盘写入失败停用 |
| src/network/directory.cpp、secure.cpp | 绑定公开身份、可重试的原子领取、认证连接与密文转发 |
| src/network/messenger.cpp | TLS 会话、首次信任、发件、解密、重连、明确的错误与回执 |
| src/network/panel.cpp、Chat.qml | 工作线程与显示模型之间的信号、用户核验及消息状态 |

## v0.5 账号、好友、离线密文与本地历史

正式服务器先验证 Signal 设备签名和账号密码或短期重连凭据。账号 UUID 独立于用户名和昵称。SQLite 保存账号、公开密钥目录、好友和密文队列，绑定关系同时核对账号 UUID、设备号及公钥。带一次性恢复码的人工设备更换保留账号 UUID，事务内撤销旧登录、预密钥及该身份的旧密文。旧联系人会进入密钥变化阻断状态。

服务器持久化以后才发 ACK。接收端完成 Signal 解密与本地状态提交后发送加密回执。会话处于可读状态后另发 Signal 已读回执。客户端保存会话快照和待发送原密文，在网络结果未知时从发件箱重试。历史数据库将正文、引用和联系人缓存写成带认证的密文，SQLite 分页和会话索引使用必要的元数据。QML 调用 `Panel`，登录和页面操作仍由后端和设备工作线程处理。

[SQLite 表与离线时序图](docs/v0.5-design.md) · [协议字段](docs/PROTOCOL.md#v05-账号联系人与可靠密文) · [实机验收](docs/v0.5-acceptance.md)

## v0.5.1 设备日志与过期同步

设备仍在一个受 Windows 数据保护接口（DPAPI）保护的快照里保存密码会话、原密文和历史日志。历史数据库提交成功后，设备把相关日志移出内存，下一次需要写快照时一起清除。进程提前退出会重放已保存的日志。历史插入按联系人、方向和消息编号去重，状态更新按认证进度处理。用户清空历史前，设备先把已移除的日志一起写入快照，避免重开后重新出现。

服务端离线队列先提交清理事务，再向已查询过该消息的发件连接通知终止状态。发件客户端保留轮询补偿。设备更换与原有账号、登录凭据和预密钥事务一起清理旧密文，并保留待投递旧密文的终止状态供发件人查询。客户端只对属于自己出站队列的同一条消息应用状态。界面由 `Panel` 把过期和设备变化显示为可主动重新发送的状态。

## v0.6.0 群聊设计

群聊复用正式账号和 Signal 两两会话（Pairwise Encryption）。客户端先重放并核验签名成员事件，再为发送快照里的每个目标分别生成密文。离线投递、认证回执和加密历史沿用原有安全边界。[群聊架构与数据库设计](docs/v0.6.0-design.md)

### 已实现部分

`GroupLedger` 在服务端 SQLite 保存事件和访问范围，成员退役时同一事务撤销相关的离线投递。`GroupBook` 使用 Windows 数据保护接口（Data Protection API，DPAPI）保存客户端验证过的事件链。`Messenger` 先提交本地认证加密的目标快照，再由 `Device` 推进每条 Signal 会话并把原密文一起持久化。`SecureRouter` 在 `Spool` 的持久化事务中校验群、版本、发送及目标设备。收件端匹配内外上下文后，先落加密历史，再提交认证回执。`Panel` 将后台结果转换为 Qt Quick 列表模型，界面按逻辑消息和目标快照分别显示历史及状态。[进度与证据](docs/v0.6.0-acceptance.md)

## v0.6.1 附件传输

BlobStore 使用单独的 SQLite 索引及 UUID 命名的密文目录。上传期间写入 `.part` 文件。清空文件缓冲并完成同目录改名之后才插入可查询记录。启动时清理已知命名规则的孤立文件。过期处理和上传清理依赖服务器时钟。

SecureRouter 在正式账号连接上处理附件请求。上传前及提交前检查好友及设备绑定。群授权检查当前签名成员版本。下载检查记录、当前设备绑定和连续群成员资格。BlobTransfer 在 Messenger 的 TLS 连接上按请求推进有限大小的密文分块。独立格式模块负责文件完整认证。Messenger::Files 使用单独的工作线程执行文件处理。上传提交后才通过 Device 的 attachment 类型发送描述。History 沿用现有加密记录，Panel 只把展示字段交给 QML。

## 统一会话与附件

History::previews 读取每个会话最新时间的最后一条，并用原上下文认证解密，附件仅提取类型和名称。摘要不增加数据库字段。Panel::refresh 对私聊、群聊分别加 p/、g/ 前缀，按置顶、时间倒序、稳定标识排序。Rows::reconcile 增量移动、插入、删除并通知变化。搜索按显示名过滤。列表刷新仍有线性查询及最坏平方级查找成本，消息正文列表的复杂更新仍会重置。

Panel::submitFiles → advance → Messenger::sendFile → Signal 附件描述。状态图标取自服务器响应、认证回执和历史目标记录。文件进度单独取自 fileProgress。

## v0.7.0 隐私加固

设备状态、会话及轮换由 Rust State 和 C++ Device 管理。Directory 只接收公钥，按身份和槽号高水位检查重放。Guard 独立持有 privacy.vault，锁定时销毁聊天界面和工作对象。安全中心由 Panel 请求 Messenger 的实时快照。认证工作池只接触口令及散列，数据库和连接仍在主线程，完成后检查连接存活、原请求、账号散列和设备绑定。[详细数据流](docs/v0.7.0-design.md)
