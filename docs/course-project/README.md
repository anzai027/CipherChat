# 课程报告与答辩素材

可按以下六页讲述。现场只用合成数据，运行截图放在交付物的独立截图目录。本文数字均来自历史内部测试，不能当作未执行的新测试。

## 1 需求和演进

同一台电脑的三个客户端分别保管自己的身份和历史，共用一个仅监听回环的服务器。v0.0 建立 Qt 工程，v0.1 验证 Signal，v0.2 完成 TLS 与分帧，v0.3 加桌面界面，v0.4 接入端到端加密，v0.5 引入账号、好友和可靠离线，v0.5.1 优化持久化，v0.6 加群聊，v0.6.1 加附件，v0.7 加隐私和锁定。v0.8 与 v0.9 独立阶段取消。1.0 仅整理交付。详见[路线图](../../ROADMAP.md)。

## 2 类关系和通信

以下路径相对 src。界面 network/Chat.qml 通过 Panel 调用业务，Rows 向列表提供数据。Panel::seen 控制阅读，Messenger 处理异步网络、请求关联和回执。Device 保管本地身份与会话，通过 CryptoEngine、Rust 外部函数接口进入官方 libsignal。Qt 信号和槽将网络事件传回界面。

~~~text
Alice 输入 → Panel → Messenger → Device → CryptoEngine → libsignal
                         ↓ 持久化会话和原密文后提交
ChatClient → TLS 1.3 → ChatServer → SecureRouter → Spool → Bob
Alice 更新逐目标状态 ← 认证回执 ← Bob 解密并可靠保存历史
~~~

在 network/protocol.cpp 查看四字节网络序长度与 JSON 分帧。TLS 保护客户端到服务器的连接，Signal 保护两台设备之间的正文。服务器能看到路由、时刻和大小。服务端保存确认不能当成设备解密，更不能当成已读。

## 3 数据库和一致性

| 位置 | 数据及约束 |
|---|---|
| network/accounts.cpp、sessions.cpp、recovery.cpp | 账号 UUID、用户名、密码验证材料和单设备身份绑定，昵称不代表密码身份 |
| network/directory.cpp、spool.cpp | 预密钥库存和一次性领取，持久化队列按投递标识去重、过期 |
| network/groups.cpp、groupledger.cpp、groupbook.cpp | 签名事件和客户端已验证群状态 |
| network/history.cpp | History::put、status、seen 管理本地消息和进度，正文认证加密，搜索在客户端完成 |
| crypto/device.cpp、vault.cpp | Windows 数据保护接口 DPAPI 保护设备快照。保留原密文，结果未知时重试相同投递，避免重复推进棘轮 |

Messenger::stock 检查库存和在途上传，Device::maintain、issue 负责维护与生成。七天轮换，退役后保留十五天。长期离线和时钟跳变有边界。安全号码核验绑定长期身份，换设备必须重新确认。

## 4 群聊与附件

群 UUID + 版本 + 前序事件摘要 + 变更 + 授权者签名 → 核验权限和设备 → 更新可信成员快照。Alice 在三人群发一句话，对 Bob 和 Carol 分别加密，逻辑消息一条，目标密文两份。成员变化后不能给新成员自动补发旧密钥。签名不能阻止服务器隐藏合法变更。

crypto/attachment.cpp 用随机文件密钥和 libsodium Secretstream 分块认证，核对终止标记和尾随数据。network/blobstore.cpp 保存一份密文。通过每位目标的 Signal 会话分别发送文件密钥和描述，下载后完成认证才交付。服务器能看到密文大小和访问权限。导出的文件、已经取得的密钥无法远程收回。

## 5 三个可讲清楚的工程案例

1. [设备恢复竞态](../v0.5.0-device-recovery-fix.md)。原 13/14，五次定向三次失败。Alice 在 Bob 换绑后立即领取，数据库查询成功却为零行，随后才出现两次上传。network/recovery.cpp 的 Accounts::replace 把新绑定和两份预密钥置于同一事务，第二份失败就回滚。检查 tests/offline.cpp，强调连接内有序不能保证两个连接之间有序。
2. [减少重复保存](../v0.5.1-performance.md)。96 条正文及回执，历史已提交后有 388 次可合并清理。设备快照 987 → 599，DPAPI 989 → 601，历史插入仍 194 次，服务端事务仍 291 次。不能删掉发送前的必要提交。耗时存在重叠和资源竞争，10 人与 50 人档曾下降，不能从次数推出吞吐同比提升。
3. [迟到领取](../v0.7.0-group-stability.md)。tests/groups.cpp 延迟真实响应，旧版移除请求却保留已尝试标记，Bob 收到 0 条。network/messenger.cpp 的 groupResume 保留 late_claim，groupFrame 重新核验群摘要、版本和目标，消费关联后才继续。修复后定向通过。历史登录和已读超时仍未完全归因。

v0.7.0 本机 Windows Release 历史记录见[逐轮数据](../evidence/stability/fixed.jsonl)与[私聊](../evidence/stability/private.jsonl)。20 人群十轮累计 1000 条逻辑消息、19000 份投递和同数已读，无丢失及重复历史。百人私聊一万条。单机进程写入计数不能当作物理磁盘写入量。

## 6 C++ 课程知识与贡献说明

类及封装隔离界面、网络和存储。network/window.cpp 用 std::unique_ptr 独占对象，体现资源获取即初始化（RAII），对象销毁时自动释放。Messenger 用容器按请求编号查找，lambda 处理异步信号，Panel 用原子状态防止已排队阅读操作越过锁定。Qt 模型提供多态接口。Rust 只承担协议库桥接。协议路由、权限、重试、群管理、历史、附件组织及桌面交互由项目实现；密码算法和底层通信见[依赖清单](../../THIRD_PARTY_NOTICES.md)。

AI 使用说明建议如实披露：负责人提出需求、调整范围与批准验收。Codex 协助设计、编写代码和测试、排查日志、执行构建和整理文档。答辩人应复核源码和实测数据，注明本人实际完成部分，不把工具生成代码描述为完全独立手写。未做独立审计，参见[安全边界](../../SECURITY.md)。
