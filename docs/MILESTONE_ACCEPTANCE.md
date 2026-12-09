# CipherChat 阶段验收

**正式结果（2026-12-08）**：负责人已批准 v0.0.0、v0.1.0 和修复后的 v0.2.0。对应提交依次为 0e93ef2、b6d62b3、62a243c。以下保留初次验收的失败、修复过程及课程待办。

## 初次验收

结论 **CONDITIONAL PASS**。v0.1 可按独立密码模块接受。v0.2 可作为本机 TLS 私聊演示基线；稳定里程碑建议等端口诊断、接收时间补齐，并由负责人明确可接受的容量后再批准。可以开始 v0.3 界面工作。课程只要求至少两个客户端，100 人属于本轮额外负载目标。

## 课程对照

依据课程任务书第 1、3、6、7 页。

| 条款 | 状态 | 实际依据 |
|---|---|---|
| 1 地址、端口、昵称、至少双端均能主动收发、重名提示 | PASS | 启动参数接受配置；NET-02、04、08。重名后可用新昵称重启。 |
| 2 在线名单、选择私聊、显示发送者时间正文、第三方隔离 | PARTIAL | NET-05 至 07。Chat.qml 的 onReceived 仅显示发件人和正文，没有时间。 |
| 3 带空格中文英文、1000 字节、连续消息边界 | PASS | NET-09 至 11。 |
| 4 传输加密、证书准备及信任边界 | PASS | TLS-01 至 10。老师允许 TLS 方案；项目另行规划的端到端集成尚未实现。 |
| 5 成熟库、可信材料配置和验证 | PASS | Qt Network、OpenSSL、私有测试 CA，过期、不受信或名称不符均拒绝。 |
| 6 离线、不可连接、断线提示、可退出或重连 | PASS | NET-12 至 16、20。发送失败独立报告，ACK 的含义显示为服务器接受转发。 |
| 通用要求：真实流程、C++ 业务、分模块、正常边界失败测试 | PASS | 真实服务与独立客户端、C++ 路由与解析、64 项验收记录。 |
| 可复现构建、样例和第三方分工 | PARTIAL | 本机新目录成功；全新机器依赖安装和最终归档尚待复跑。 |
| 同版本源码 ZIP、报告 PDF、介绍 PPTX、本人运行证据和 AI 说明 | NOT IMPLEMENTED | 当前交付是阶段验收记录，课程最终材料需另行准备。 |

## 人工验收

在项目根目录打开 PowerShell，准备 README 和 DEPENDENCIES 所列的 Qt、MSVC、Rust、protoc 和 OpenSSL。已有本机 SDK 和离线依赖缓存时可执行：

```powershell
$env:PROTOC='C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_NET_OFFLINE='true'
scripts\acceptance.cmd build/manual-review
$env:Path="$PWD/build/sdk/bin;$env:Path"
python scripts/load.py build/manual-review
python scripts/certs.py build/manual-certs
./build/manual-review/chat_server.exe build/manual-certs/server.pem build/manual-certs/server.key 9443
```

构建和证书目录都应选新名字。负载脚本在当前容量下预期返回 2。保持服务器窗口打开，在第二个 PowerShell 设置同样的 Qt PATH，再运行：

```powershell
foreach ($name in 'Alice','Bob','Charlie') {
    Start-Process ./build/manual-review/chat_client.exe -ArgumentList "localhost 9443 build/manual-certs/ca.pem $name"
}
```

Alice 选择 Bob 发送“明天下午三点开会”，Bob 回复“好的”。核对 Charlie 没有私聊正文，观察收到的消息缺少时间。关闭 Bob，观察名单刷新。用重复昵称启动窗口，检查 duplicate_name。关闭服务器，观察窗口断线。本人保留这些运行截图；离线投递、占用端口和证书错误的自动化复验见测试报告。只批准本地验收分支，合并、正式标签和推送仍待负责人授权。

## 2026-12-08 修复后的验收结论

原 64 项实测复核为 64 PASS、0 FAIL、0 BLOCKED、0 SKIPPED。另计缺证书诊断、原进程仍能登录、五个新增负载档及 100 并行握手共 8 PASS。历史 62/64 的原始记录保留。修复范围为 NET-17 和 PERF-04，课程对照表中的时间显示、最终材料和跨机安装仍待后续工作。技术上可提请 v0.3 GUI 开发前的人工验收。发布标签应落在含修复和本次验收文档的稳定提交上。[修复和实测数据](TEST_REPORT.md#2026-12-08-验收修复复跑)

## 2026-12-09 v0.5.0 发布复验

负责人已批准 v0.5 里程碑验收与有条件发布。候选分支 `feature/accounts` 指向 `306a7ff775d0e414cdacf602819f3d4ad7f8f63c`，本地 `main` 已从 `4b0e233` 快进到候选提交。历史纠正提交 `a60e852` 仍在候选提交的祖先链中，涉及的 7 个文件逐行复核后确认保留原有内容。待发布的 Git 历史与截图已完成敏感数据检查。[检查范围和命令](TEST_REPORT.md#v050-正式发布复验)

全新 Windows x64 Release 构建通过。发布回归 13 项通过、1 项失败。设备恢复后客户端已收到新身份并将其纳入信任，首次发送时服务器返回 `no_prekey`，新设备未收到该条消息。复跑重现原断言失败。发布流程暂停，远程 `main` 仍以 `4b0e233` 为基线。尚无正式 `v0.5.0` 标签，`perf/v0.5.1-stabilization` 等待稳定版本。[失败断言、命令及原始日志位置](TEST_REPORT.md#v050-正式发布复验)
