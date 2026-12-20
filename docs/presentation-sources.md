# CipherChat 期末项目介绍 · 28 页内容来源索引

## 版本与阅读方式

- 课程材料对应软件提交 `be492a219f3ad417bcb22871be97b95d619010df`，即 `refactor/desktop-ui` 在编制时的提交。桌面重构未打新标签。最后一个正式标签 `v1.0.0` 指向 `3919635e547e20c14f540be38c3df67797094f32`，两者的登录与聊天界面不同。
- 未单列版本的技术论述、源文件行号和截图均取自 be492a2。下表 N 代表 `src/network/`，C 代表 `src/crypto/`。代码节选保留原行号，省略部分行并缩短缩进。图中流程为教学简图，时序箭头表示业务先后关系，不是抓包数据。
- 教师原始《理论课期末课程项目.pdf》第 1 页规定 C++ 业务逻辑、测试与 AI 披露，第 3 页给出六项基础要求、示例和选做功能，第 7 页要求可独立阅读、实际截图及文件命名。学生信息按本机待核对报告封面读取。该报告仍为旧版，不能用其界面和验收结果替代当前分支。
- 本机截图来自 `tests/panel.cpp` 第 35–41 行的 `PanelTest::shot`，用 Qt 的 grabWindow 获取合成账户真实窗口。图片名见各页备注。不同用例使用独立临时目录，文本和时间各自独立，并非同一次手工录屏。第 4 页的会话文字是任务书复现输入。

## 逐页索引

| 页 | 论述或图示 | 直接依据 |
|---|---|---|
| 01 | 封面与版本 | N/brand.png，DESIGN.md，PanelTest::group 第 336 行 group-attachment.png，git log -1。 |
| 02 | 离线交流与信任边界 | ARCHITECTURE.md、SECURITY.md、docs/PROTOCOL.md，N/messenger.cpp 的 Messenger::transmit，N/spool.cpp 的 Spool::save。 |
| 03 | 课程完成范围 | 任务书第 3 页、REQUIREMENTS.md、docs/USER_GUIDE.md。N/panel.cpp 757–766 的 Panel::submit 与 N/messenger.cpp 1216–1221 的 Messenger::send 以 UTF-8 字节数限制正文。N/accounts.cpp 的 username 处理用户名。昵称与离线状态同题例的差异单列。 |
| 04 | 启动及双端操作 | scripts/demo.cmd、scripts/certs.py 和 docs/DEMO_GUIDE.md。当前高级设置按 N/Chat.qml 22–85 与 docs/USER_GUIDE.md。PanelTest::connections 442 的 advanced.png、PanelTest::accounts 580 的 offline.png。默认 8443 与脚本演示 18443 不同。复现时应使用当前源码构建的客户端，旧版便携包不含本次界面。 |
| 05 | 技术选型 | CMakeLists.txt、N/CMakeLists.txt、C/rust/Cargo.toml、DEPENDENCIES.md、THIRD_PARTY_NOTICES.md。Schannel 与 OpenSSL 分工据本机 build/delivery/验收记录.md，限定于 v1.0.0 便携包。 |
| 06 | 架构图 | N/panel.h、messenger.h、network.h、secure.h，C/device.h。ChatServer::start、SecureRouter::route、Device::seal、Vault::save 分别承担连接、路由、加密和状态持久化。 |
| 07 | UML 类图 | N/panel.h 126，messenger.h 113–117，secure.h 12–19、39–43，network.h 37–58，desktop.h 6–12，C/device.h 75–76。Panel 使用 Messenger，worker 为其 Qt 父对象。History 由独占指针管理。 |
| 08 | 虚函数与动态绑定 | N/network.h 37–41、secure.h 12、18–19。N/server.cpp 69、87 由 ChatServer 构造时选定路由对象并调用虚函数，N/secure.cpp 183 定义 SecureRouter::route。 |
| 09 | 析构与独占所有权 | C/engine.h 41–45、engine.cpp 33–39。CryptoEngine 构造函数、Deleter::operator()、cc_create 和 cc_destroy。 |
| 10 | Qt 线程、信号与模型 | N/panel.cpp 40–47、148–154，Panel::Panel 调用 moveToThread、invokeMethod 与 connect。N/desktop.h 6–13 的 Rows::data、roleNames、reconcile，N/filejobs.cpp 196–204 的线程池任务。 |
| 11 | 标准容器、算法与 Lambda | N/secure.cpp 196–199 使用 std::array 保存随机数。N/panel.cpp 413、822–828 中 std::find_if 查找消息，Panel::refresh 用 std::sort 排序。QList 属于 Qt。 |
| 12 | 消息帧与异步解析 | N/protocol.cpp 的 Protocol::encode 10–16 与 Protocol::next 25–34，network.h 15、server.cpp 81–90。示例 4 + 32 − 14 = 22 字节，长度字段不计自身。 |
| 13 | TLS 与端到端保护 | N/messenger.cpp 82–101 的 Messenger::login，N/server.cpp 101–109 的 ChatServer::start，SECURITY.md 和 docs/PROTOCOL.md。 |
| 14 | 预密钥与双棘轮 | C/rust/Cargo.toml、Cargo.lock 固定 [libsignal 10415b1](https://github.com/signalapp/libsignal/tree/10415b1cce9e96880e6c0161d0380ec133790efc)。C/rust/src/state.rs 150–181、486–510、555–563、706–717。参考 [PQXDH](https://signal.org/docs/specifications/pqxdh/) 与 [Double Ratchet](https://signal.org/docs/specifications/doubleratchet/)。示意图只解释经典链密钥派生。 |
| 15 | C++ 与 Rust 边界 | C/engine.cpp 41–53 的 CryptoEngine::call，C/rust/src/lib.rs 51 的 cc_call，state.rs 493、510、555 的 initiate_session、message_encrypt、message_decrypt。 |
| 16 | 私聊时序 | N/Chat.qml 1015，panel.cpp 641、757–766 的 send 与 submit，messenger.cpp 1216–1247、1192–1206 的 send、transmit、retry、frame。C/device.cpp 283、320 的 seal、open。N/spool.cpp 的 save、fetch。 |
| 17 | 账号与核验 | N/accounts.cpp 20–30 的 hash、verify，secure.cpp 196–199，panel.cpp 604 的 Panel::compare，docs/v0.5-design.md。PanelTest::identity 661、668 对应 number.png 和 changed.png。 |
| 18 | 离线补收与幂等 | N/spool.cpp 的 Spool::save、fetch、consume，N/history.cpp 49–52 的唯一约束，Messenger::retry。tests/offline.cpp 的 ledger 584–610、restart 633–713、expiry 470 起。 |
| 19 | 群聊加密与权限 | N/messenger.cpp 471 的 Messenger::sendGroup、C/device.cpp 278 的 Device::sealGroup、N/groupledger.cpp 79、99 的 authorize、append，docs/v0.6.0-design.md。n 为已加入群的成员人数，含发送者。 |
| 20 | 附件密文与密钥分离 | C/attachment.h 的 chunk、limit，C/attachment.cpp 147–181 的 Codec::seal。N/blobstore.cpp 的 begin、append、finish，N/filejobs.cpp 的 Messenger::saveFile。docs/PROTOCOL.md 区分 64 KiB 加密块和 24 KiB 网络块。group-attachment.png 为本轮截图局部。 |
| 21 | SQLite、AAD 与本机密钥 | N/history.cpp 49–55、106–157 的 History::aad、put、page，C/vault.cpp 的 Vault::save。tests/history.cpp 的 HistoryTest::persistence 52 起与 125–130 的子进程重新读取逻辑。v1.0.0 的 cipherchat.history 通过，用时 1.39 秒。 |
| 22 | 重构后的会话、菜单与主题 | N/Chat.qml 667、920、998，MessageStatus.qml、Glyph.qml、Theme.qml。PanelTest::group 第 232、251、267、336 行分别对应 group-chat、message-menu、group-compact-dark、group-attachment。设计依据 docs/ui-review/windows.md。 |
| 23 | 隐私功能 | N/guard.cpp、window.cpp、Messenger::stock 第 945 行，C/device.cpp 的 maintain、issue，docs/v0.7.0-design.md、SECURITY.md。PanelTest::localLock 第 83 行 locked.png，group 第 353 行 security-dark.png。 |
| 24 | 功能、边界、并发测试 | 见下方测试记录。当前截图专项与历史全量测试分列，均非公网结果。 |
| 25 | 操作次数图 | docs/v0.5.1-performance.md 的 profile_workload 对比。Windows x64 Release，96 条计时正文加 1 条预热，快照 987→599，DPAPI 989→601，队列事务 291→291。纵轴是次数，不是延迟或物理写盘量。 |
| 26 | 迭代与协作 | AGENTS.md、ROADMAP.md、CHANGELOG.md、docs/course-project/README.md、docs/ui-review/windows.md、git log 和 git tag。v0.3、v0.4 为阶段，无正式标签。v1.0.0 的隔离构建依据本机 build/delivery/验收记录.md。 |
| 27 | 第三方许可 | THIRD_PARTY_NOTICES.md 第 7–15 行、LICENSES/、docs/ui-review/Lucide-LICENSE.txt、docs/ui-review/README.md。许可摘要不能代替完整的再分发核对。 |
| 28 | 总结、局限、展望 | SECURITY.md、docs/USER_GUIDE.md、docs/v0.7.0-acceptance.md、docs/TEST_REPORT.md。公网部署已取消，未做独立审计。 |

## 第 24 页测试记录

- 当前 be492a2，在 Windows 11 x64 的已有 Release 目录 build/refine-dev，使用 MSVC、Qt 6.12.1。运行 build/B.cmd，核心命令为 `cmake --build build/refine-dev -j 5 --target panel_test` 和 `ctest -V -R "panel$" --test-dir build/refine-dev -j 1 --output-on-failure --no-tests=error`。E2EE_EVIDENCE、V05_EVIDENCE、V051_EVIDENCE、V060_EVIDENCE、V061_EVIDENCE 均设为本机 build/cc-report-shots 的绝对路径，CIPHERCHAT_MOSAIC=1。输出见本机 build/cc-report-panel.log 和 build/refine-dev/panel-results.txt。CTest 的 cipherchat.panel 1/1 通过，入口 31.26 秒，总计 31.33 秒。Qt Test 10 项通过，含初始化与清理，0 失败、0 跳过。共 23 张合成窗口图。未重跑大规模压测。
- docs/TEST_REPORT.md 末尾“桌面方案 B”在 ae93580 完整回归 26/26，1502.88 秒。“桌面连接专项”记录 startup、network、desktop、panel 四个入口 4/4，53.37 秒。不是 be492a2 的全量复测。
- docs/evidence/stability/private.jsonl 的百人单轮，sent、delivered、read 均为 10000，lost 与 duplicates 为 0。docs/evidence/stability/fixed.jsonl 的十轮分别汇总 logical、authenticated_deliveries、authenticated_reads 为 1000、19000、19000，lost 与 duplicate_history_rows 均为 0。每轮重新启动进程并使用独立数据库，详见 docs/v0.7.0-group-stability.md。两个场景均为 v0.7.0 开发阶段记录。
- 本机 build/delivery/CTest.txt 第 25 项 attachments_large 105.18 秒，含准备与比对。v1.0.0 全量 26/26，总计 1078.68 秒。另见 docs/v0.6.1-acceptance.md 与 tests/attachments.cpp 的格式、错误密钥、篡改和截断测试。
