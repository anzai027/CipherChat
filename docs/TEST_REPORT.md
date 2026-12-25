# 新版桌面直连 Azure · 2026-12-25

本地分支 `release/desktop-azure`，整合提交 `574c4db` 的两个父提交是桌面 `aa79405` 和云端部署 `53f042f`。服务器和访问规则均未变更。以下为 Windows 11 x64、Qt 6.12.1、MSVC、Ninja 的 Release 定向验收。按负责人要求尽快交付，不做压力测试，未执行完整发布回归，未发布正式版本。

- 北京时间 08:18 起，`python scripts/azure/probe.py $site` 通过。TLS 1.3，证书链、服务器地址和部署记录中的叶证书一致。
- 已部署版的 `scripts/azure/accept.ps1 -Phase exchange` 通过，21.868 秒。3 个合成账号添加好友、核对安全号码、收发私聊及回执、三人群消息、图片和 70,000 字节文件，核对内容，收件人离线时入队。相同运行编号执行 `resume` 和 `restored`，分别 7.460 和 3.642 秒，离线补收及附件重新下载比对通过。
- 合并源码运行 `scripts\azure\client.cmd`，另用 `cmake --build "$env:CIPHERCHAT_SITE\release" -j 6 --target cipherchat_test panel_test journey_test network_test desktop_test visual_test`。用 `ctest --test-dir "$env:CIPHERCHAT_SITE\release" -j 1 -R '^cipherchat\.(startup|network|desktop|visual|ui_exit|ui_files|journey|panel)$'` 通过 8/8，204.50 秒。修正标题及恢复预设后，重跑 startup、journey、panel 通过 3/3，85.47 秒。
- 合并版 `accept.ps1 -Candidate <私有子目录> -Phase desktop -Run <同一编号>` 及 `-Phase chat` 在 Windows 原生窗口通过，分别 3.311 和 39.731 秒。用之前合成账号验证预设恢复、登录及用户名恢复、密码清空和设置中不保存密码。两个加载正式 Chat.qml 的测试窗口分别用回车和发送按钮互发单行、多行中文，核对本次双方消息编号、正文一致、后台送达和切回已读。两端已有核验状态均保留。
- 最初离屏测试通过功能断言，但字体缺失，截图显示方框。桌面和聊天检查已切换到 Windows 原生窗口。复查两端实图，中文和双勾可读。双窗口测试记录一条 Qt 动画驱动停止警告。截图留在本机 `build/azure-review/native`。同一台电脑连接真实云端，未覆盖异地双机。
- 仅使用隔离合成资料。测试账号仍在服务端。公开证书、真实地址、构建缓存和私有成品均留在 Git 外。访问仍受网络出口限制。未签名，未经独立安全审计。
- 用 `scripts\azure\client.cmd pack` 打包，重新链接后测试程序再次登录通过，8.307 秒。ZIP 共 41,884,184 字节，SHA-256 为 `22CB31B067DF926A77F9F6D3C0C9DF6DE839C4224EF11B13689DEB6E3D8BF562`。检查 1,570 个文件。初筛命中 Qt 网络库中的五个密钥格式字样，均为以零字节结尾的常量，两个库与原 Qt 套件逐字节一致。未检出私钥、用户库和测试程序。解压后主程序、服务器、两个核心动态库和公开根证书均与打包输入匹配。
- 移除开发工具路径后，解压的 `cipherchat.exe --smoke-test`、附加 `--local`、本机加 `--reduce-motion` 的两种参数顺序均退出 0，资料子目录正确。首轮脚本用 PowerShell 7.6 将 `CIPHERCHAT_LOCAL_CA` 设成空字符串，本机模式退出 1。对照实验证实，显式空值会拒绝启动，正确移除变量后正常。私有包的 local.cmd 提供具体文件。程序本体测独立启动，云端聊天使用同源码的 Qt 测试窗口，未在解压程序中手动互发。新增测试资料目录格式尚未重新注册验证。

---

# Azure 小范围部署验收 · 2026-12-24

本节仅记录 `deployment/azure` 的部署验收。稳定标签 `v1.0.0` 和 `main` 指向 `3919635`。新分支基于原桌面重构历史，保留到 `8d7e141` 的界面改动。构建和验收在独立 Git 工作树进行。没有合入主分支、重新发布标签或推送。具体操作见[运维文档](AZURE.md)。

本次核心提交为 `02bde70`（Linux 服务端）、`0f79db0`（Windows 预设与资料隔离）、`e1263e9`（界面集成和键盘回归）、`5141d2a`（安装、证书与更新工具）。部署后的界面分支仍独立开发，后续改动不计入本次验收。

## 环境和命令

- Windows 11 x64、MSVC、Qt 6.12.1、libsodium 1.0.22、ZXing 2.3.0、Rust 1.98.1 MSVC、CMake 与 Ninja。私有包的地址、证书、编译缓存和测试用户资料都在仓库外。
- 本机 Docker 里的官方 Ubuntu 24.04 x86-64 镜像，GCC 13.3、Qt 6.4.2、libsodium 1.0.18、Rust 1.98.1。libsignal 固定在 `10415b1cce9e96880e6c0161d0380ec133790efc`。C++ 与 Cargo 各自限 4 路。本地构建避免在小内存虚拟机上编译 Rust。
- 云端 Ubuntu 24.04.5 LTS，2 个虚拟处理器、1 GiB 内存、无交换分区，已有 30 GiB 系统盘。实测 Linux 可见内存 836 MiB，重启后的空闲测试时段服务占用约 32 MiB，根分区约 26 GiB 可用。未在 Azure 配置图形桌面或新建付费资源。

Linux 发布构建和实际部署使用过的核心命令如下。内网地址和公网地址由管理端提供，首次安装与后续更新是不同阶段。

~~~bash
JOBS=4 bash scripts/azure/build.sh build
sudo bash prepare.sh
sudo env SSH_CONNECTION="$SSH_CONNECTION" bash firewall.sh "$admin" "$nic"
sudo bash install.sh "$nic" "$vm"
sudo systemctl start cipherchat
sudo bash install.sh
sudo systemctl is-enabled cipherchat
sudo journalctl -u cipherchat -n 50 --no-pager
~~~

Windows 在 x64 开发环境设置 `CIPHERCHAT_DEPS`、`PROTOC` 与仓库外的 `CIPHERCHAT_SITE`。以下是可复现的构建与定向测试命令。实际按改动分组执行，不将多次运行相加当作独立用例数。`remote_test` 只显式运行，不随常规 CTest 在公网上注册账号。

~~~bat
cmake -S . -B build\win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=%CIPHERCHAT_DEPS%\sdk" "-DCIPHERCHAT_SODIUM_ROOT=%CIPHERCHAT_DEPS%\libsodium-1.0.22\libsodium" "-DPROTOC=%PROTOC%"
cmake --build build\win -j 4 --target cipherchat chat_server remote_test visual_test journey_test panel_test cipherchat_test desktop_test network_test history_test
ctest --test-dir build\win -j1 --output-on-failure --no-tests=error -R "^cipherchat\.(startup|network|desktop|history|visual|journey|panel)$"
scripts\azure\client.cmd pack
~~~

首轮还按下面的分组构建相应目标并回归。公网三个阶段与桌面复验的命令详见 [accept.ps1 说明](AZURE.md#windows-打包与测试)。

~~~bat
cmake --build build\win -j 4 --target network_test attachments_test accounts_test directory_test privacy_test offline_test auth_test sealed_test visual_test journey_test panel_test groups_test
ctest --test-dir build\win -j1 --output-on-failure --no-tests=error -R "^cipherchat\.(network|panel|journey|visual|attachments_format|accounts|directory|privacy|offline|device_recovery|auth|sealed|groups_state|groups_crash|attachments_storage|group_delay)$"
~~~

## 实际公网验收

所有账号、消息、群、附件均为合成数据。三个客户端实例运行在同一台 Windows 机器，真实流量经批准的公网出口到 Azure。群组和私聊测试在客户端库中执行，界面登录另用加载正式 QML 的进程执行。没有向真实联系人发消息。

| 输入和动作 | 观察到的结果 |
| --- | --- |
| 云端安装与网络 | 仅允许一个已批准的 /32 到指定网卡的 TCP 22 和 18443，UFW 启用。临时管理监听已关闭，18443 由 `chat_server` 独占。无 SSH 会话时聊天仍可用。 |
| TLS 验证 | 从公网取得 TLS 1.3 连接，对端证书与签发的证书一致。改用错误名称或不信任该 CA，连接分别被拒绝。Windows 客户端核验通过。 |
| `remote_test exchange` | 17.172 秒。注册 3 个账号，按用户名查找、申请并接受 3 组好友。双方算出的安全号码相同，故意填错时拒绝验证。 |
| Signal 私聊 | 核对消息标识和完整原文、双端会话、解密回执、已读回执。无关测试账号未收到私聊。 |
| 三人群聊 | 两人接受邀请后，两个接收端均解密出相同的群消息。 |
| 图片和文件 | 合成 PNG 148 字节、跨加密分块的文件 70,000 字节，均经认证后下载，逐字节相同。 |
| 离线与更新 | 收件人退出后，发送端得到 `queued`。所有客户端退出。重复安装同版本、终止服务进程触发自动恢复、通过 Azure 重启整台虚拟机。各阶段待投递密文均保留 1 条。 |
| 开机恢复 | `systemctl` 报告 `enabled` 和 `active`。账号、好友、群事件、待投递密文和附件数分别为 3、3、5、1、2。两个 SQLite 库只读 `quick_check` 均为 `ok`，文件权限均为 0600。云端实际程序、桥接库和服务单元摘要与本机包一致。 |
| `remote_test resume` | 1.889 秒。发送者未重新登录时，收件人在另一个进程收到并解密原消息，之前核验的身份仍标为已验证。回执后复查，待投递密文变为 0，两个库仍正常。 |
| `remote_test restored` | 收件人从历史记录重新下载上述两个附件，认证和原文比对均通过。初测 4.991 秒，交付版复验 3.761 秒。 |
| `remote_test desktop` | 交付版两次独立进程登录分别为 1.927、2.024 秒。第二次在全新解压副本中仅加测试程序和 Qt 测试库，使用随包的 Windows TLS 后端。已检查内置证书、地址、端口、自动恢复用户名、密码框为空、配置无测试口令、登录后安全页的 TLS、证书与历史状态。 |
| 独立运行 | ZIP 扫描 1,569 个文件，未发现私钥、账号库、真实会话文件或测试程序。去掉开发工具路径后，交付的 `cipherchat.exe` 标准、本地、减少动画、两种顺序的本地加减少动画启动均退出 0。两份本机资料使用不同目录，服务只监听回环地址，本地证书通过，Azure CA 拒绝本地演示证书。 |

## 本机验证和曾经的失败

- Linux 首次链接因元对象编译器生成了客户端符号而失败。服务端构建排除客户端声明后通过。最终 `cipherchat.listener` 1/1 通过，安装目录程序复验也通过。覆盖无效监听参数拒绝、另一接口不可达、TLS 1.3、错误名称拒绝、账号库和附件索引创建。Windows 对本机 Ubuntu 容器的 `exchange`、`resume` 也通过。
- Windows 最初在受限环境测试，套接字访问遇到 10013 错误，`journey` 与 `panel` 失败。放到可正常联网的环境后仍复现了恢复默认时没有选择内置证书的问题。修正后，`network`、`attachments_format`、`accounts`、`directory`、`privacy`、`offline`、`device_recovery`、`auth`、`sealed`、`visual`、`journey`、`panel`、`groups_state`、`group_delay`、`groups_crash`、`attachments_storage` 共 16/16 通过，332.65 秒。整合 `f3934c7` 后 3 项界面回归全部通过。
- 首次公网界面检查已登录，但未打开安全设置页就读取了按需刷新状态，断言失败。检查程序改为进入设置页，并按测试目录隔离设置后通过。离屏模式出现字体目录提示，解压副本使用原生 Windows 平台时通过。
- 整合 `8d7e141` 后首轮 6/7 通过。`PanelTest::group` 在第 268 行未取得引用。诊断单例通过，记录显示发出回车时菜单仍在展开，原失败的唯一触发条件未确定。测试改为等待菜单完全展开和目标获得键盘焦点，再逐字比较引用文本。未延长超时。定稿后先运行 `cipherchat.panel`，1/1 通过，耗时 29.01 秒，内部 10 个检查通过。再运行 `startup`、`network`、`desktop`、`history`、`visual`、`journey`，6/6 通过，耗时 92.90 秒。[Qt 菜单展开状态](https://doc.qt.io/qt-6/qml-qtquick-controls-popup.html#opened-prop)
- 隔离签发测试拒绝了本地演示用的 2048 位请求。用 3072 位请求重新签发后，CA 保持不变，新地址通过、旧地址被拒、重复初始化被拒。改动安装脚本副本后，更新校验拒绝继续。
- 管理端口仍受当前网络限制。云端观察到测试期间到聊天端口的 6 次请求，22 端口为 0。门户内的 SSH 回环握手成功，密钥认证开启，密码登录关闭。首次管理指纹经管理平面核验。经授权临时使用已受限的聊天端口完成部署，移交前关闭该管理入口。重启后再次确认没有临时 SSH 监听。后续在本地通过 22 端口直接查询状态仍被断开。已实测 Linux 端同版本升级和 Windows 的 `Check`，未通过当前网络跑通 `manage.ps1 Update` 的完整 22 端口上传流程。

未进行百人压测、长稳测试、真实多地多设备操作、付费备份、备份还原或破坏性升级回滚实验。本次没有独立安全审计。合成账号仍在服务端，验收完成后已删除本次临时加密口令文件。日志和失败证据留在本机，报告不收录真实地址、口令、密钥、主机指纹、测试身份或用户数据。

---

# v0.1–v0.2 阶段验收 · 2026-12-07

被测业务版本 `973b7c5`，自动化测试提交 `95e14a5`，复现脚本提交 `a498fbf`。本节为本轮结果，分隔线以下为以前的记录。[运行输出摘录](evidence/acceptance.txt) · [安全审查](SECURITY_REVIEW.md) · [课程对照与人工操作](MILESTONE_ACCEPTANCE.md)

## 环境与执行记录

Windows 11 26H2 26300.9974，Ryzen AI 7 H 350，16 个逻辑处理器；MSVC 19.51.36256.0、Qt 6.12.1、CMake/CTest 4.3.3、Ninja 1.13.2、Git 2.54.0.windows.1。Rust/Cargo 1.98.1 MSVC，protoc 26.1，Python 3.14.7。命令行 OpenSSL 3.5.7；Qt 实际加载 3.5.9。Release 的 Qt、Rust DLL、网络和离屏窗口均能启动。仅测试 Windows x64；复用了已下载的 Qt SDK 与 Cargo 源码缓存，两个新目录都独立生成 CMake 缓存、Cargo target、对象和二进制。

| 实际操作 | 退出码及关键输出 |
|---|---|
| `git status -sb`、`git branch -avv`、`git log --oneline --all --graph -16`、逐级 `git merge-base --is-ancestor`、`git fsck --full` | 起始工作区干净。master → feature/libsignal → feature/network，fsck 列出 dangling 对象，未报告缺失对象。 |
| `git switch -c test/v0.2-acceptance feature/network` | 0，本地验收分支。 |
| `cmd /c build\verify.cmd acceptance`（原有本机辅助脚本，首次创建 build/acceptance） | CMake 和 Ninja 成功，56/56；首次沙箱内 CTest 3/4，网络失败，退出 8。 |
| 允许本机回环后，用同一命令编译新增用例并复跑 | CTest 3/4，退出 8；网络明细定位到占用端口的输出检查。随后拆开断线测试，单独把已知断言标为 Qt XFAIL。 |
| `scripts\acceptance.cmd build/acceptance-release`（设置 PROTOC 和离线 Cargo） | 全新目录，0。56/56，CTest 4/4，29.88 秒。启动 0.14、密码 0.16、FFI 12.90、网络 16.55 秒。 |
| `crypto_test.exe -o build/acceptance/crypto-acceptance.txt,txt`，`network_test.exe -o build/acceptance-release/network.txt,txt` | 各 0。Qt 共 11 和 17 个通过项，含框架项；网络的 occupied 内含一次预期失败。Rust 单独 2/2。 |
| `python scripts/load.py build/acceptance` | 2，第 65 个连接被拒绝时主动停止 100 客户端档；前三档完整完成。 |
| `cargo +1.98.1-x86_64-pc-windows-msvc metadata --format-version 1 --locked --filter-platform x86_64-pc-windows-msvc --manifest-path src/crypto/rust/Cargo.toml` | 0，143 条包记录（含项目），见[实际版本、声明许可证与来源](evidence/dependencies.tsv)。Cargo.lock SHA-256 为 `0B39C7DB0000672A4F07B403C05FC5504D8EEA088FC5E7471E1FB75186A91777`。 |

干净构建中 CMake 报可选的 Vulkan 头文件缺失；未观察到编译器警告、链接失败或上述运行入口缺 DLL。独立联网下载、换电脑安装、Debug 配置和安装包分发均未验证。构建脚本包含传给 CMake 的完整参数。CMake 调用 Cargo build/test 时使用 `--manifest-path src/crypto/rust/Cargo.toml --target-dir <新目录>/cargo --target x86_64-pc-windows-msvc --release --locked`，Rust 测试另加 `--lib`。

## 验收统计

共 64 项，62 PASS、2 FAIL、0 BLOCKED、0 SKIPPED，执行通过率 62 ÷ (62 + 2) = 96.875%。100 客户端档实际执行了准入测试，其消息阶段无数据。TLS-08 是静态核查。构建、课程条款、CTest 注册入口、Qt 的多个断言以及重复运行均不另外累计。NET-17 即使在 Qt 中显示 XFAIL，仍计验收失败。

### 密码

| Test ID | Component | Test Objective | Input / Operation | Expected Result | Rationale | Actual Result | Status | Evidence | Notes |
|---|---|---|---|---|---|---|---|---|---|
| CRYPTO-01 | 密码 | 独立身份 | 各建 Alice、Bob 引擎 | 两个非空公钥不同 | 密码引擎接口和固定版本 libsignal | 均生成，且不同 | PASS | init | — |
| CRYPTO-02 | 密码 | 建立会话 | 双方固定公钥，Alice 导入 Bob 预密钥包 | 建立成功且首包可读 | 密码引擎接口和固定版本 libsignal | 建立成功，首包类型为 3 | PASS | exchange | — |
| CRYPTO-03 | 密码 | Alice 发给 Bob | 发送含零字节的 A、B | 逐字节还原 | 密码引擎接口和固定版本 libsignal | 3 字节匹配 | PASS | exchange | — |
| CRYPTO-04 | 密码 | Bob 回复 | 加密 reply | Alice 还原 | 密码引擎接口和固定版本 libsignal | 类型 2，内容一致 | PASS | exchange | — |
| CRYPTO-05 | 密码 | 状态推进 | 发送 256 条唯一编号消息并比较前后快照 | 逐条一致且状态改变 | 密码引擎接口和固定版本 libsignal | 全部匹配，状态不同 | PASS | volume | — |
| CRYPTO-06 | 密码 | 多语言 | 混合中文、English、Emoji 与空格 | 原样解密 | 密码引擎接口和固定版本 libsignal | 混合文本匹配 | PASS | volume | — |
| CRYPTO-07 | 密码 | 长度 | 加密 0、1、999、1000、1024、8192 字节 | 各长度完整返回 | 密码引擎接口和固定版本 libsignal | 六组逐字节匹配 | PASS | lengths | — |
| CRYPTO-08 | 密码 | 篡改 | 翻转首包中间一个字节 | 拒绝且无明文 | 密码引擎接口和固定版本 libsignal | 拒绝，原件仍可用 | PASS | tamper | — |
| CRYPTO-09 | 密码 | 错误密钥 | 另一 Bob 引擎解密给原 Bob 的首包 | 拒绝且原接收者可用 | 密码引擎接口和固定版本 libsignal | 错误引擎无明文 | PASS | wrongKey | — |
| CRYPTO-10 | 密码 | 重放 | 重复投递已经解密的密文 | 返回 Duplicate | 密码引擎接口和固定版本 libsignal | 错误码和空输出匹配 | PASS | tamper | — |
| CRYPTO-11 | 密码 | 乱序 | 按 4、0、3、1、2 投递五条密文 | 逐条得到对应编号 | 密码引擎接口和固定版本 libsignal | 五条正确 | PASS | exchange | — |
| CRYPTO-12 | 密码 | 身份替换 | 改用另一 Bob 公钥和预密钥包 | 拒绝并保留原信任 | 密码引擎接口和固定版本 libsignal | 两次 Identity，原会话可用 | PASS | identity | — |
| CRYPTO-13 | 密码 | 进程恢复 | 写状态的进程退出，新进程从匿名管道接收快照 | 拒绝旧包并双向通信 | 密码引擎接口和固定版本 libsignal | 两个子进程正常退出 | PASS | restart | 未持久化到文件 |
| CRYPTO-14 | 密码 | 失败原子性 | 加密 1 MiB 加 1 字节，比较前后快照 | 报错、状态一致，可继续 | 密码引擎接口和固定版本 libsignal | Invalid，状态相同，后续成功 | PASS | rejectedEncryption | — |
| CRYPTO-15 | 密码 | 跨语言接口 | 空指针、超限、非法角色、清理两次、注入 panic | 安全错误码，内部错误停用引擎 | 密码引擎接口和固定版本 libsignal | 8 轮创建销毁及边界断言通过 | PASS | tests::boundaries | — |

### 网络

| Test ID | Component | Test Objective | Input / Operation | Expected Result | Rationale | Actual Result | Status | Evidence | Notes |
|---|---|---|---|---|---|---|---|---|---|
| NET-01 | 网络 | 监听 | 启动服务器子进程，端口参数 0，读取端口并连接 | 返回可用非零端口 | docs/PROTOCOL.md 和课程私聊要求 | 成功监听实际连接 | PASS | initTestCase / routing | — |
| NET-02 | 网络 | 双客户端 | 两条独立 TLS 连接互发 | 两端均可主动收发 | docs/PROTOCOL.md 和课程私聊要求 | 200 条匹配 | PASS | load 2 | — |
| NET-03 | 网络 | 三人在线 | 三个独立 chat_client 进程加观察者 | 名单出现四人 | docs/PROTOCOL.md 和课程私聊要求 | 四人在线 | PASS | windows | — |
| NET-04 | 网络 | 重名 | 第四连接再次登录 Alice | 拒绝昵称 | docs/PROTOCOL.md 和课程私聊要求 | duplicate_name | PASS | routing | — |
| NET-05 | 网络 | 名单变化 | 登录三人，关闭一人 | 名单 3 变 2 | docs/PROTOCOL.md 和课程私聊要求 | 观察者名单更新 | PASS | routing | — |
| NET-06 | 网络 | 私聊 | Alice 发向小明（Bob 角色） | 对端收到正文与正确发件人 | docs/PROTOCOL.md 和课程私聊要求 | 18 条逐条匹配 | PASS | routing | — |
| NET-07 | 网络 | 第三方隔离 | Eve 同时保持连接并监听 | Eve 正文计数为 0 | docs/PROTOCOL.md 和课程私聊要求 | 0 条 | PASS | routing | — |
| NET-08 | 网络 | 同时双向 | 两个异步客户端同时向对端发 100 条 | 双方各收齐 100 条 | docs/PROTOCOL.md 和课程私聊要求 | 200 条收齐 | PASS | load 2 | — |
| NET-09 | 网络 | 多语言多行 | 正文含中文、English、Emoji、换行及空格 | 每个字节匹配 | docs/PROTOCOL.md 和课程私聊要求 | 全部匹配；网络层验证 | PASS | load 2 | 现有界面输入为单行 |
| NET-10 | 网络 | 长消息 | 网络发送 8100 字节中文和 1024 字节混合正文 | 单条完整还原 | docs/PROTOCOL.md 和课程私聊要求 | 完整收到 | PASS | routing / load | — |
| NET-11 | 网络 | 连续消息 | 每端连续发送编号 1 到 100 | 无遗漏、重复、拼接或截断 | docs/PROTOCOL.md 和课程私聊要求 | 6200 条逐条核对 | PASS | load 2/10/50 | — |
| NET-12 | 网络 | 收件人离线 | 关闭 Bob 后 Alice 继续发 | 失败并给出原因 | docs/PROTOCOL.md 和课程私聊要求 | offline | PASS | routing | — |
| NET-13 | 网络 | 主动退出 | Bob 调用 close | 剩余名单及时更新 | docs/PROTOCOL.md 和课程私聊要求 | 名单变为两人 | PASS | routing | — |
| NET-14 | 网络 | 进程被终止 | 强制结束三个 GUI 进程 | 从服务器在线表清理 | docs/PROTOCOL.md 和课程私聊要求 | 只剩观察者 | PASS | windows | — |
| NET-15 | 网络 | 服务器关闭 | 连接另一服务器并终止该进程 | 客户端收到 stopped 并离线 | docs/PROTOCOL.md 和课程私聊要求 | 断线且可再次发起连接 | PASS | disconnections | — |
| NET-16 | 网络 | 错误端口 | 重新连接已停止监听的回环端口 | 连接失败、原因非空 | docs/PROTOCOL.md 和课程私聊要求 | 第二次 stopped，状态 Offline | PASS | disconnections | — |
| NET-17 | 网络 | 端口占用 | 用相同证书和占用端口启动第二个服务 | 退出且明确提示地址或端口占用 | docs/PROTOCOL.md 和课程私聊要求 | 退出 1；默认输出 0 字节，强制输出 77 字节通用提示 | FAIL | occupied | 已知断言 XFAIL |
| NET-18 | 网络 | ACK 对照 | 按每条请求编号和收件方正文分别计数 | 正常链路 ACK 与收件一致 | docs/PROTOCOL.md 和课程私聊要求 | 6200 个 ACK，6200 条收到 | PASS | routing / load | 只确认服务器排队；无客户端送达回执 |
| NET-19 | 网络 | 反冒用 | 合法会话附加其他 from，再发正常消息 | 拒绝额外字段，实际发件人由服务器填写 | docs/PROTOCOL.md 和课程私聊要求 | invalid_message；随后为 Validate | PASS | validation | — |
| NET-20 | 网络 | 反复连接 | 同一 Qt 客户端登录、关闭 20 次 | 每次上线、离线、名单移除 | docs/PROTOCOL.md 和课程私聊要求 | 20 轮成功 | PASS | reconnect | 未跟踪所有系统句柄 |

### 分帧

| Test ID | Component | Test Objective | Input / Operation | Expected Result | Rationale | Actual Result | Status | Evidence | Notes |
|---|---|---|---|---|---|---|---|---|---|
| PROTO-01 | 分帧 | 完整帧 | 解析一个完整合法帧 | Ready 和原类型 | 四字节大端头、长度限制与字段约定 | 合法对象读出 | PASS | bounds | — |
| PROTO-02 | 分帧 | 拆开长度头 | 逐字节添加四字节头 | 收齐前返回 More | 四字节大端头、长度限制与字段约定 | 中间均等待 | PASS | frames | — |
| PROTO-03 | 分帧 | 拆开消息体 | 逐字节添加中文 JSON | 完整前等待 | 四字节大端头、长度限制与字段约定 | 末字节到达后正确解析 | PASS | frames | — |
| PROTO-04 | 分帧 | 多帧一起到达 | 同一缓冲连续提供两条已完成帧 | 两次 Ready | 四字节大端头、长度限制与字段约定 | 逐帧读出 | PASS | frames | — |
| PROTO-05 | 分帧 | 完整帧加半个头 | 追加完整帧和下帧前两字节，再补齐 | Ready、More、Ready | 四字节大端头、长度限制与字段约定 | 顺序符合 | PASS | segmentation | — |
| PROTO-06 | 分帧 | 随机分片 | 固定种子 20261207，100 帧，每段 1 至 70 字节 | 顺序和原内容相同 | 四字节大端头、长度限制与字段约定 | 编号 0 至 99 正确 | PASS | segmentation | — |
| PROTO-07 | 分帧 | 空与零长度 | 空正文的长度头、空对象、空类型 | Invalid | 四字节大端头、长度限制与字段约定 | 逐项拒绝 | PASS | frames / bounds | — |
| PROTO-08 | 分帧 | 最大合法帧 | 65536 字节合法 JSON | Ready | 四字节大端头、长度限制与字段约定 | 读出 test | PASS | bounds | — |
| PROTO-09 | 分帧 | 超长帧 | 长度 65537 | 读正文前 Invalid | 四字节大端头、长度限制与字段约定 | 立即拒绝 | PASS | frames | — |
| PROTO-10 | 分帧 | 异常整数 | 长度字段全为 FF | 无符号上限值被拒绝 | 四字节大端头、长度限制与字段约定 | Invalid | PASS | bounds | — |
| PROTO-11 | 分帧 | 非法 JSON | 单字节左大括号、数组根 | Invalid | 四字节大端头、长度限制与字段约定 | 均拒绝 | PASS | frames | — |
| PROTO-12 | 分帧 | 缺字段与错类型 | 缺 to、整数 text、非字符串 type | 错误并停止相应操作 | 四字节大端头、长度限制与字段约定 | 非法请求返回 invalid_message；非法类型 Invalid | PASS | validation / bounds | — |
| PROTO-13 | 分帧 | 未知类型 | 登录后发送 unknown | 拒绝 | 四字节大端头、长度限制与字段约定 | invalid_message | PASS | validation | — |
| PROTO-14 | 分帧 | 残帧断开 | 发给观察者的帧缺末两字节后关闭 | 观察者收不到正文，名单清理 | 四字节大端头、长度限制与字段约定 | 0 条；发送者退出名单 | PASS | validation | — |
| PROTO-15 | 分帧 | 有界异常输入 | 独立解析器交替处理两种非法帧共 2048 次 | 逐次拒绝并完成循环 | 四字节大端头、长度限制与字段约定 | 2048 次完成；长度检查先于正文读取 | PASS | bounds | 未做堆剖析或无限输入证明 |

### TLS

| Test ID | Component | Test Objective | Input / Operation | Expected Result | Rationale | Actual Result | Status | Evidence | Notes |
|---|---|---|---|---|---|---|---|---|---|
| TLS-01 | TLS | 受信证书 | 指定测试 CA 连接真实服务 | 握手并登录 | TLS 1.3、证书链及名称验证设计 | 三人在线 | PASS | routing | — |
| TLS-02 | TLS | 不受信 CA | 换独立 CA | 登录前拒绝 | TLS 1.3、证书链及名称验证设计 | stopped，无 online | PASS | certificateErrors | — |
| TLS-03 | TLS | 过期 | 同 CA、主机、密钥，有效期截止 2020-01-02 | 过期证书拒绝 | TLS 1.3、证书链及名称验证设计 | openssl 确认为过期，Qt 登录失败 | PASS | expired | — |
| TLS-04 | TLS | 名称不符 | 指定 wrong.invalid | 名称验证失败 | TLS 1.3、证书链及名称验证设计 | 拒绝且未登录 | PASS | certificateErrors | — |
| TLS-05 | TLS | 缺少 CA | 不存在的 CA 文件 | 配置失败时关闭 | TLS 1.3、证书链及名称验证设计 | invalid_ca、Offline | PASS | missingCa | — |
| TLS-06 | TLS | 普通 TCP | 直接发送登录帧 | 无法建立应用会话 | TLS 1.3、证书链及名称验证设计 | 连接关闭，无 welcome 或 users | PASS | plaintext | — |
| TLS-07 | TLS | 协商参数 | 读取已建立连接的版本和套件 | 协商 TLS 1.3 | TLS 1.3、证书链及名称验证设计 | TLSv1.3，TLS_AES_256_GCM_SHA384 | PASS | wire | — |
| TLS-08 | TLS | 校验绕过 | 检查生产源码中校验模式、名称、错误处理和跳过校验调用 | 始终校验证书 | TLS 1.3、证书链及名称验证设计 | VerifyPeer，指定 CA 与名称，未发现绕过 | PASS | src/network/client.cpp 与源码搜索 | — |
| TLS-09 | TLS | 握手失败恢复 | 过期证书失败后用同一客户端连接合法服务 | 离线后重新登录 | TLS 1.3、证书链及名称验证设计 | 拒绝一次，随后 online | PASS | expired | — |
| TLS-10 | TLS | 线路保密 | 透明 TCP 中继记录双向数据，端点收发随机标记 | 线路无标记，端点还原 | TLS 1.3、证书链及名称验证设计 | 108 和 131 字节中均无标记，端点还原 | PASS | wire | 一次合成正文，未保存原始流 |

### 性能

| Test ID | Component | Test Objective | Input / Operation | Expected Result | Rationale | Actual Result | Status | Evidence | Notes |
|---|---|---|---|---|---|---|---|---|---|
| PERF-01 | 性能 | 2 客户端 | 每连接 100 条，每条 1024 字节 | 全部 ACK 且完整收到 | 本轮指定的并发目标 | 200/200 | PASS | load 2 | — |
| PERF-02 | 性能 | 10 客户端 | 同上，10 条独立连接 | 同上 | 本轮指定的并发目标 | 1000/1000 | PASS | load 10 | — |
| PERF-03 | 性能 | 50 客户端 | 同上，50 条独立连接 | 同上 | 本轮指定的并发目标 | 5000/5000 | PASS | load 50 | — |
| PERF-04 | 性能 | 100 客户端 | 依次登录，准备 100 条独立连接 | 全部登录后每端发送 100 条 | 本轮指定的并发目标 | 第 65 个被重置，已接纳 64 个，消息阶段未启动 | FAIL | load 100 | 100 人档无吞吐或时延数据 |

## 性能实测

每档单独启动真实服务器，Python 异步客户端各用独立、验证证书的 TLS 连接，同一进程内模拟多个用户。各客户端向下一个用户环形投递，每轮等待自己的 ACK 和上一位用户的正文。使用唯一编号并比较完整 1024 字节正文，再用有序响应检查末尾有无重复。每档超时 60 秒。本轮只测一遍，各项延迟从写入前到收件方读取并解析计算；吞吐量按实际收到的唯一消息数除以发送阶段用时。百分位按排序后向上取整位置取样。

| 客户端 | 收到/发送 | 成功/丢失/重复 | 吞吐（条/秒） | 平均 / P50 / P95 / P99（毫秒） | 服务器 CPU | 峰值工作集 MiB | 连接异常 |
|---:|---:|---|---:|---|---:|---:|---:|
|2|200/200|100% / 0% / 0%|4666.1|0.353 / 0.271 / 0.751 / 2.290|0.00%|22.61|0|
|10|1000/1000|100% / 0% / 0%|8404.2|0.942 / 0.712 / 1.986 / 3.680|6.57%|23.70|0|
|50|5000/5000|100% / 0% / 0%|8567.3|4.964 / 4.758 / 7.955 / 9.303|6.86%|28.90|0|
|100|未发消息|无数据|—|—|—|—|1 次重置后停止|

CPU 为服务器进程用户态及内核态时间差除以墙钟时间和 16 个逻辑处理器；2 人档仅 0.0429 秒，读数低于 CPU 计时分辨率。工作集取 Windows 报告的服务器进程自启动以来峰值，含握手。三档期间未观察到崩溃、死锁或超时。短时闭环负载不能推断极限吞吐、长期泄漏、GUI 内存上限或事件循环最长停顿。

---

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

## 2026-12-08 验收修复复跑

基线 d88cafa。NET-17 修复 c41c804，PERF-04 修复 32ed8cb。历史 62/64 记录见上，本次按相同 Test ID、原输入、原断言重新验收。原 64 项为 **64 PASS、0 FAIL、0 BLOCKED、0 SKIPPED**。新增独立场景 8 项均通过，合计 72/72。CTest、Qt 生命周期项及重复运行不叠加计数。[逐用例输出及前后原始负载记录](evidence/acceptance-fix.txt)

| 原组别 | 通过数 | 本次证据 |
|---|---:|---|
| CRYPTO | 15/15 | crypto_test 全部用例，Rust boundaries 及另一协议用例通过 |
| NET | 20/20 | network_test、下列负载档，occupied 移除 XFAIL，保留原端口号和 in use 断言 |
| PROTO | 15/15 | 原 frames、bounds、segmentation、validation 用例均通过 |
| TLS | 10/10 | 原证书与连接用例通过；静态复查 client.cpp 仍限制 TLS 1.3、VerifyPeer、指定 CA 和校验名，src 无 ignoreSslErrors、VerifyNone |
| PERF | 4/4 | 原 2、10、50、100 档逐人登录后并发收发，每人 100 条，每条 1024 字节 |
| 新增 | 8/8 | 缺证书不会误报占用、原服务继续接纳登录、32/63/64/65/80 五档、100 并行握手后并发收发 |

**实际执行。** Windows x64、MSVC Release、Qt 6.12.1。本地回环，复用 SDK 与 Cargo 下载缓存。首次增量编译发现过期证书测试仍按布尔值调用启动接口（C2440），改为检查成功时的空错误字符串，保留原过期证书拒绝断言。全新 build/acceptance-fixed 完成 56/56 步，CTest 4/4、退出 0，共 44.85 秒（启动 0.43、密码 0.34、Rust 24.02、网络 19.93）。另行直接运行 Qt 得到 11 和 17 个通过项，均含生命周期项；Rust 2/2。命令如下，Qt 直接运行时另设置 CERT_SCRIPT、CERT_PYTHON 以及 Rust DLL 搜索路径。

```powershell
$env:PROTOC='C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_NET_OFFLINE='true'
$env:Path="$PWD/build/sdk/bin;$env:Path"
scripts/acceptance.cmd build/acceptance-fixed
python scripts/load.py build/acceptance-release --counts 32 63 64 65 80 100
python scripts/load.py build/acceptance-fixed
python scripts/load.py build/acceptance-fixed --counts 100 --parallel
```

**端口占用。** 旧版默认输出 0 字节；强制 Qt 日志仍只有通用提示。新版真实输出示例为 `Port 55094: address in use (The bound address is already in use)`，退出码 1，原服务仍可登录。Windows 子系统原已设为 Console。listen.cpp 直接写 stderr，server.cpp 的 ChatServer::start 用 serverError 区分 AddressInUseError，并携带 errorString。

**容量定位。** 同一脚本、同机、同等证书验证运行旧版：32/63/64 档均完成全部消息；65/80/100 档均在第 65 次尝试记录 TCP=65、TLS=65、登录=64、WinError 64，整档未进入发消息阶段，脚本最终退出 2。旧 server.cpp 在 nextPendingConnection 取出已握手连接后，用 children().size() >= 64 触发 abort。修复后 server.cpp 每接纳一个会话加一、断开减一，上限见 network.h（128）。监听队列、TLS 握手和登录的 5 秒期限、系统 socket 配置、证书验证及负载总限时均保持原值。Qt 的 pending 队列管理待取出的连接，事件循环在收到信号时循环取出；成功跑过同机 100 并行握手也验证了旧边界来自应用层。[Qt 监听队列接口](https://doc.qt.io/qt-6/qtcpserver.html)

| 建连方式 | 请求 | TCP/TLS/登录 | 发/ACK/收 | 丢失/重复/断线 | 条/秒 | P50/P95/P99 毫秒 | CPU % / 峰值 MiB |
|---|---:|---|---|---|---:|---|---|
| 依次 | 2 | 2/2/2 | 200/200/200 | 0/0/0 | 2292.4 | 0.672/1.306/1.976 | 4.48 / 22.58 |
| 依次 | 10 | 10/10/10 | 1000/1000/1000 | 0/0/0 | 3375.4 | 2.392/4.037/5.205 | 4.61 / 23.63 |
| 依次 | 32 | 32/32/32 | 3200/3200/3200 | 0/0/0 | 4226.1 | 5.902/11.644/15.514 | 6.06 / 26.96 |
| 依次 | 50 | 50/50/50 | 5000/5000/5000 | 0/0/0 | 3185.9 | 13.203/22.522/27.004 | 5.29 / 29.06 |
| 依次 | 63 | 63/63/63 | 6300/6300/6300 | 0/0/0 | 3583.9 | 15.18/25.549/36.582 | 5.72 / 30.95 |
| 依次 | 64 | 64/64/64 | 6400/6400/6400 | 0/0/0 | 3688.6 | 16.256/22.573/26.291 | 5.23 / 31.0 |
| 依次 | 65 | 65/65/65 | 6500/6500/6500 | 0/0/0 | 3799.2 | 16.113/23.774/27.591 | 5.65 / 31.01 |
| 依次 | 80 | 80/80/80 | 8000/8000/8000 | 0/0/0 | 3263.7 | 23.56/32.161/35.53 | 5.06 / 33.12 |
| 依次 | 100 | 100/100/100 | 10000/10000/10000 | 0/0/0 | 3148.7 | 29.919/41.576/56.214 | 5.01 / 35.99 |
| 并行 | 100 | 100/100/100 | 10000/10000/10000 | 0/0/0 | 2666.6 | 30.012/58.46/85.647 | 4.66 / 38.61 |

所有客户端登录后保持连接，由不同客户端并发发送并校验发件人、编号及完整正文。延迟从写请求前计到收件客户端解析正文后；CPU 为消息阶段服务端进程占全机逻辑 CPU 的平均比例，内存为服务端进程峰值工作集。吞吐按实收正文计，排除握手和登录。两次修复后负载命令退出 0。以上是单机单轮测量，期间另有回归测试运行。

## 2026-12-08 正式版本发布回归

三个版本分别在 main 对应提交上重新配置、构建并运行 CTest（Windows x64、MSVC Release）。所有命令退出码为 0，使用本机已准备的 SDK 与离线 Cargo 缓存。

| 附注标签 | 提交 | 实际构建目录 | 发布前回归 |
|---|---|---|---|
| v0.0.0 | 0e93ef2 | build/windows | CTest 1/1，0.30 秒；cipherchat_qmllint 通过 |
| v0.1.0 | b6d62b3 | build/v01 | CTest 3/3，5.91 秒 |
| v0.2.0 | 62a243c | build/acceptance-fixed | CTest 4/4，24.50 秒；全部负载档与 100 并行握手通过 |

实际命令：依次运行本机 build/verify.cmd windows、v01、acceptance-fixed（分别执行 CMake 配置、构建及 CTest）；v0.0 另运行 `cmake --build build/windows --target cipherchat_qmllint`。v0.2 另运行 `python scripts/load.py build/acceptance-fixed` 以及同一命令加 `--counts 100 --parallel`。对应构建参数与测试脚本见本报告前文。版本管理文档单独提交，三个标签保留各自验收时的源码和测试。

## v0.3 桌面客户端（2026-12-08，等待人工验收）

Windows 11 x64、MSVC Release、Qt 6.12.1。全新 build/gui-release 完成 51/51 个构建步骤。CTest 共 5 项通过、0 项失败，用时 39.72 秒。其中启动 0.29 秒、密码 0.18 秒、Rust 边界 13.35 秒、网络 19.12 秒、桌面交互 6.64 秒。命令均从仓库根目录执行。

```powershell
$env:PROTOC='C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_NET_OFFLINE='true'
$env:GUI_EVIDENCE="$PWD/docs/evidence/gui"
.\scripts\acceptance.cmd build/gui-release
$env:Path="$PWD/build/sdk/bin;$env:Path"
python scripts/load.py build/gui-release
python scripts/load.py build/gui-release --counts 100 --parallel
```

上述三个命令退出码均为 0。按此前验收表复核，CRYPTO 15、NET 20、PROTO 15、TLS 10、PERF 4、追加 8，共 72 项通过。原有测试文件和负载脚本与稳定基线一致。静态检查确认客户端仍要求 TLS 1.3、指定 CA、VerifyPeer 和校验名，src 中未发现 ignoreSslErrors 或 VerifyNone。GUI 专项另计一个完整场景。

九档依次连接全部通过。独立并行档 100 个客户端全部完成 TCP、TLS 和登录，发送、确认、接收均为 10,000，重复和断连均为 0。每条正文 1024 字节。吞吐 5314 条/秒，P50/P95/P99 延迟为 10.901/44.194/57.212 毫秒，服务端 CPU 4.46%，峰值工作集 37.22 MiB。[九档原始输出](evidence/gui/load.jsonl) · [并行档原始输出](evidence/gui/parallel.jsonl)

### 三轮实际窗口检查

1. 首轮无屏幕平台截图中文字呈方框，改用 Windows 原生窗口抓图，中文可读。登录表单偏上，原生直角输入框与其他控件不协调。将表单垂直居中，统一输入框圆角，突出登录按钮。[首轮原生截图](evidence/gui/round1.png) · [最终登录页](evidence/gui/login.png)
2. 在 720 个逻辑像素宽的深色窗口检查长中文、换行与发送区。输入区边界不清，随后增加主题背景、边框和键盘焦点提示。三窗口键盘测试首跑未取得输入焦点；改为激活 Alice 窗口并断言焦点后发送，保留原确认断言。[第二轮截图](evidence/gui/round2.png) · [最终深色窄窗口](evidence/gui/compact.png)
3. 检查浅色对话和重名失败页。将重名提示改为中文、修正命令行登录后表单仍显示默认连接参数的问题，空输入时降低发送按钮亮度。最终干净构建再抓取四个状态。[私聊](evidence/gui/chat.png) · [重名提示](evidence/gui/error.png)

网络回归用独立服务进程和三个 GUI 进程验证登录与退出。新增桌面测试在同一进程内建立真实服务、三个独立窗口和三个 TLS 客户端，验证键盘发送、换行、中文、连续消息、长正文、未读计数、私聊隔离、离线失败及重复昵称。截图由 QQuickWindow::grabWindow 采集。系统中文输入法候选窗选词、跨屏 DPI 切换和长时间运行内存增长尚待人工检查。消息只保存在本次登录的内存中，暂无历史条数上限；ACK 表示服务器已接受转发。实际操作步骤见[桌面设计与验收](../DESIGN.md)。

## v0.4 Signal 桌面集成 · Windows 本机复验

MSVC 14.51.36231、Qt 6.12.1、Rust 1.98.1、Ninja、Release、Windows x64。项目自带 Cargo.lock，以离线缓存构建固定的 libsignal 提交。SQLite 通过 Qt SQL 的 QSQLITE 插件使用。当前 Qt SDK 的 CMake 包目录没有 QtKeychain 包，本阶段用 Windows 自带的用户范围 DPAPI 保护快照及发件箱，不需要设置系统级凭据。

```powershell
$env:PROTOC='C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_NET_OFFLINE='true'
$env:E2EE_EVIDENCE="$PWD/docs/evidence/e2ee"
scripts/acceptance.cmd build/e2ee-verified
$env:PATH="$PWD/build/sdk/bin;$env:PATH"
python scripts/load.py build/e2ee-verified
python scripts/load.py build/e2ee-verified --counts 100 --parallel
```

新目录中完成 100/100 构建步骤。CTest 9/9 通过，0 失败，耗时 74.93 秒。包括 startup、storage、crypto、ffi、network、desktop、directory、sealed 和 panel。storage 子进程在写盘之后以 73 非正常退出，父进程仍能恢复；该行为是测试输入，storage 目标退出码为 0。测试中另有真实的磁盘提交失败。此项不涉及真实断电或操作系统崩溃。原 TLS 九档全部通过；独立并行档 TCP、TLS、登录各 100，发送、确认、接收各 10,000，重复及断连均为 0。负载运行与构建有部分重叠，其速率仅供这次回归参考。原始输出见[九档](evidence/e2ee/tls-regression.jsonl)与[并行档](evidence/e2ee/tls-parallel.jsonl)。

首轮 CTest 的 sealed 测试失败，Qt Test 明确记录 no_prekey 和收到 0 条、预期 1 条。原因是设备已出现在名单，但首次上传仍在网络队列中。修正 SecureRouter 后，第一份预密钥成功入库才公布新设备在线；保留原来的首条消息断言通过测试。另一次开发中构建遇到 LNK2019，当时工作树中的新回执信号与此前已编译的 Qt 元对象不同步。最终使用上述独立目录从头构建通过。

服务器见证点在 TLS 解密与应用层路由之间。sealed 用例实际观察 Alice 的首条正文、Bob 的四条回复及对应五条加密回执，共十个密文信封。逐帧检查字段集合和密文数据，两端验证解密内容，Carol 接收计数为零。panel 用真实 Qt Quick 窗口显示核验号码和公钥替换阻断。检查截图后修正了浅色主题下对话框的背景对比度，并在打开弹窗时固定所展示的号码。[18 项用例与人工验收](v0.4-acceptance.md)

最终复跑使用 scripts/acceptance.cmd build/e2ee-final。独立目录完成 101/101 步，CTest 9/9 通过，耗时 55.84 秒。随后调整 Rows::replace，使联系人目录变化时相同消息记录保留原位；在同一目录执行 cmake --build build/e2ee-final 和 ctest --test-dir build/e2ee-final --output-on-failure，9/9 通过，耗时 41.59 秒。正式客户端、服务端和 Cargo 输出的 Signal DLL 位于同一构建树，部署文件与 Cargo 原件 SHA-256 相同。未修改系统安全配置。

正式程序独立进程补验使用 build/e2ee-final/chat_server.exe、一个 cipherchat.exe 和两个 chat_client.exe。三个客户端使用独立临时 CIPHERCHAT_PROFILE，经本机可信 CA 登录。只读查询服务端 SQLite 得到 3 个不同账号、3 个不同身份公钥、6 份可领取预密钥；三个 GUI 进程均存活，检查程序退出码为 0。此补验在 offscreen 模式检查进程和协议，真实截图另由原生 panel 测试采集。

首次建会话时的连续输入另作了专项回归。请求预密钥期间，草稿按本机递增序号排列。测试在同一轮事件处理中提交 9 条消息并逐条核对到达顺序，随后反向发送 4 条，检查共 26 个密文信封及回执。最终完整回归 9/9，0 失败，耗时 40.42 秒。负载对照使用 build/e2ee-verified 的相同设备加解密、持久化及 TLS 路径，每个联系人在首轮只有一份待发送草稿。之后的界面刷新、首次多草稿排序和删除闲置测试接口由 build/e2ee-final 的回归覆盖。

两轮负载命令如下。输出采用新文件，复跑时请使用一个尚未存在的文件名。

```powershell
python scripts/benchmark.py build/e2ee-verified --counts 2 10 50 100 --rounds 2 --output docs/evidence/e2ee/comparison.jsonl
```

两轮对照共 16 组，全部退出码 0。TLS 与 Signal 各收到 32,400 条，Signal 返回 32,400 份经过认证的解密回执。两次 100 客户端 Signal 各发送并解密 10,000 条。所有组实际重复和丢失均为 0。各档吞吐、首批与已有会话延迟、两端 CPU 和内存见[性能报告](v0.4-performance.md)及[逐轮数据](evidence/e2ee/comparison.jsonl)。

### 2026-12-09 文档复核与回归复跑

在 `feature/e2ee` 的 `85c27d3` 上复用已有的 Windows x64 Release 构建目录，同一天只更新项目文档。以下命令在项目根目录执行。

```powershell
$env:PROTOC='C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_HOME="$PWD/build/registry"
$env:CARGO_NET_OFFLINE='true'
$env:PATH="$env:USERPROFILE/.cargo/bin;$PWD/build/sdk/bin;$env:PATH"
cmake --build build/e2ee-final
ctest --test-dir build/e2ee-final --output-on-failure --no-tests=error
```

- 增量构建退出码 0，Cargo 确认 Release 产物并执行运行库复制步骤。
- 第一遍 CTest 在受限执行环境运行，5 项通过、4 项未通过，耗时 151.31 秒，退出码 8。network 超时，desktop、sealed、panel 失败。sealed 日志显示在线名单未凑齐预期的两位联系人。
- 在允许本机回环和原生窗口的环境中，用同一目录和相同命令复跑。9 项通过、0 项失败、0 项跳过，耗时 34.42 秒，退出码 0。网络 18.84 秒、桌面 5.45 秒、密文路径 5.52 秒、身份界面 3.37 秒。两次之间测试断言、证书验证、超时和程序代码保持一致。
- 本次复核重新汇总了现有 16 组性能记录，未重跑负载。课程报告的文件清单、源码位置和设计依据见[开发总结](v0.4-summary.md)。

## v0.5 账号存储专项

Windows x64，Qt 6.12.1，MSVC Release，官方 libsodium 1.0.22。校验下载包 SHA-256 与上游一致。以现有 CMake 构建目录执行 `cmake --build build/e2ee-final --target accounts_test` 及 `ctest --test-dir build/e2ee-final -R "^cipherchat[.]accounts$" --output-on-failure --no-tests=error`。首次测试目标缺少头文件搜索路径，修正 CMake 后构建退出码 0，专项 1/1 通过（0.87 秒）。

用例检查大小写用户名冲突、错误密码、密码正确但设备错误、旧密码拒绝、关闭数据库后新密码仍可登录及身份公钥保持一致。另检查测试数据库包含 Argon2id 参数，未包含用例密码。

账号接入正式 TLS 后，在 x64 开发环境中执行 `cmake --build build/e2ee-final` 和 `ctest --test-dir build/e2ee-final --output-on-failure`。全部构建完成，11/11 通过，耗时 48.50 秒。新增 auth 测试经真实 TLS 验证注册、拒绝无账号证明的旧登录、拒绝正确密码但设备不同的登录，以及修改密码后仅新密码有效、账号和公钥不变。

好友和资料功能接入后用相同两条命令复跑，构建成功，11/11 通过，耗时 51.02 秒。账号专项另检查用户名查找、资料编辑、未被邀请者无法批准、拒绝、接受、数据库重新打开后的好友关系、删除和双向黑名单影响。之后的离线集成测试会另覆盖真实连接的好友路径。

离线密文队列接入后复跑，构建成功，12/12 通过，耗时 55.47 秒。offline 专项耗时 8.23 秒，包含容量、过期、重复 UUID、冲突密文、错误接收者，以及三台设备经真实 TLS 的好友申请、离线首次建会话、重新启动服务与收件客户端、原密文解密和认证回执。专项查询数据库和排队帧均未找到测试正文，且第三设备不能确认别人的排队消息。

接入加密历史后，构建成功，13/13 通过，耗时 59.16 秒。加密历史专项耗时 1.76 秒。用例插入 141 条独立消息，检查每页上限 60 条、搜索跨批次、其他联系人隔离、置顶、静音、未读、删除、数据库重开，以及更换实际 DPAPI 受保护密钥后拒绝打开。样本数据库未出现正文标记。

加入设备绑定的重连会话后，全套 13/13 通过，耗时 57.49 秒。offline 专项关闭服务器并在同一端口重建，Alice 使用会话凭据再次经 TLS 及设备签名验证，无需重复输入密码。重启的 Bob 登录后从同一份服务器密文恢复，双方本地历史读取原正文。

加入 Signal 已读回执、引用和受保护联系人缓存后，Windows 增量构建成功。全套 13/13 通过，耗时 62.33 秒。offline 用例验证解密后仍没有已读事件，打开会话后才收到加密已读回执，重复标记不会再发出一份回执。原生 panel 用例使用实际账号连接和临时设备，抓取注册、好友申请和服务器已保存但对端离线三种状态。

## v0.5 Windows x64 干净验收

环境为 Windows x64 Release、MSVC 19.51.36256、Qt 6.12.1、Rust 1.98.1、Python 3.14.7、Ninja 和 libsodium 1.0.22。使用已有的 Qt SDK、Cargo 下载缓存和 SHA-256 校验后的官方 libsodium SDK。独立目录从头生成构建文件和产物。

```powershell
$env:PROTOC='C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_NET_OFFLINE='true'
$env:V05_EVIDENCE="$PWD/docs/evidence/accounts"
scripts/acceptance.cmd build/v05-final
```

脚本依次调用 CMake 配置、Ninja 构建以及带 `--output-on-failure --no-tests=error` 的 CTest。退出码 0，131/131 构建步骤，**14 PASS、0 FAIL、0 SKIPPED**，耗时 118.21 秒。Qt 配置报告可选 Vulkan 头文件不可用，原生窗口截图及两套桌面测试均通过。

| 入口 | 秒数 | 验证范围 |
| --- | ---: | --- |
| startup | 0.20 | 正式桌面入口启动 |
| storage | 0.28 | 受保护文件、写盘失败、故障中断后恢复 |
| crypto | 0.15 | 原密码协议、失效输入和设备隔离 |
| ffi | 11.41 | Rust 外部函数接口边界及 panic |
| network | 18.44 | TLS、证书验证、分帧、中文私聊及第三端隔离 |
| desktop | 6.11 | 原 TLS 测试桌面交互回归 |
| accounts | 1.11 | Argon2id、唯一用户名、密码变更、好友及黑名单 |
| directory | 0.15 | 预密钥目录绑定和原子领取 |
| history | 0.78 | 子进程读取、分页、搜索、未读、删除和错误密钥 |
| offline | 22.04 | 三账号离线跨重启、幂等、过期、容量、写入锁失败、恢复码和身份警告 |
| profile_workload | 15.79 | 96 条真实 Signal 正文、认证解密和加密已读回执 |
| auth | 28.20 | 真实 TLS 登录、设备冲突、重复登录、改密和频率限制 |
| sealed | 5.28 | v0.4 的密文字段检查、双向通信和回执 |
| panel | 7.96 | 实际 Qt 窗口的注册、好友申请、离线状态和原身份警告 |

恢复的首次编译将投递刷新片段放进错误函数，MSVC 报 `C2065`。片段移回消息处理函数后，通过 14 项增量回归，随后独立构建也全部通过。开发中 `9502c9a` 的部分暂存片段排列和已测工作树不一致，`a60e852` 以独立修复提交纠正；上述最终测试使用纠正后的源码。

### v0.5 安全与异常验收对照

| 要求编号 | 观察方法与边界 |
| --- | --- |
| 1、2、3 | auth 与 accounts 实测注册、大小写重名、错误密码、限频、用户名与设备不匹配、同一身份重复登录、改密及公钥保持。 |
| 4 | accounts 实测关系授权、接受、拒绝、删除和黑名单，offline 与 panel 经真实 TLS 走申请和接受。 |
| 5、6、7、8 | offline 实测第三账号不能确认私信、队列文件和信封未出现样本正文、收件端离线保存及跨重启解密。 |
| 9、10 | offline 实测服务器重建、客户端重启和自动重连、UUID 幂等、拒绝冲突和重复已读。crypto 与 storage 保留重复密文、缓存回执和跨进程恢复断言。 |
| 11、12 | history 在独立进程解密已有 SQLite 聊天记录，另测账号不匹配及替换本地密钥后拒绝打开。 |
| 13、14 | 恢复时通过身份唯一约束故障验证事务回滚。队列以独占事务模拟写入失败，另测容量与过期。storage 保留真实 DPAPI 文件提交故障测试。 |
| 15、16 | offline 实测受控设备更换和拒绝复用恢复码，旧联系人保留警告直至明确处理。TLS 路径签名和密码失败退出，原明文测试服务器是独立目标。 |
| 17 | 样本 SQLite 和密文字节扫描、生产日志调用静态核查、真实性能输出检查。此项未做系统级分页、备份和崩溃转储的敏感数据取证。 |
| 18 | 用 141 条数据库记录实测每页 60 条与跨批搜索。512 条窗口模型和 128 条发件箱上限来自源码检查。没有对百万条记录或长期运行做内存压力实测。 |

[本机操作与原生截图](v0.5-acceptance.md) · [数据库结构](v0.5-design.md) · [细粒度计时](v0.5-performance.md)

另启动本次构建的正式 `chat_server.exe`，以临时证书和资料确认 TLS 1.3、拒绝无账号字段的旧证明、八张生产 SQLite 表、以及不存在账号时无法签发恢复码。第一次外部检查的断言通过，但 Python 检查器未关闭只读连接，Windows 拒绝清理临时文件。修正检查器显式关闭连接后整项退出码 0。

旧 TLS 性能九档及独立 100 并行档全部通过。旧隔离 TLS 和 v0.4 Signal 夹具通过经证书验证的 IPv4 地址完成两轮、共 16 组。所有组退出码 0，旧 Signal 两轮各有一个 100 客户端、10,000 条密文档通过。正式 v0.5 账号路径另用两端 96 条正文测量，数据和三条运行命令见[性能剖析与旧负载回归](v0.5-performance.md)。

### 2026-12-09 v0.5 文档复核

在 `feature/accounts` 的 `a4173e4` 上复用 Windows x64 Release 构建目录和 Qt、Cargo 缓存。实际命令在 Visual Studio x64 开发环境中运行。

```powershell
$env:CARGO_HOME="$PWD/build/registry"
$env:CARGO_NET_OFFLINE='true'
$env:PATH="$env:USERPROFILE/.cargo/bin;$PWD/build/sdk/bin;$env:PATH"
cmake --build build/v05-final
ctest --test-dir build/v05-final --output-on-failure --no-tests=error
```

增量构建退出 0。CTest 14 项通过、0 项失败、0 项跳过，118.70 秒，退出 0。其中正式账号路径性能专项 19.62 秒，含 96 条正文、解密和已读回执。旧版多人负载数据沿用原始记录。本次源码、测试和构建配置无改动。[十二问总结](v0.5-summary.md)

## v0.5.0 正式发布复验

2026-12-09，工作区干净时将本地 `main` 从 `4b0e233` 快进到获准复验的候选提交 `306a7ff775d0e414cdacf602819f3d4ad7f8f63c`。构建环境为 Windows x64、MSVC 19.51.36256、Ninja、Qt 6.12.1、Rust 1.98.1 和 libsodium 1.0.22。使用已有依赖缓存、新建项目构建目录。

| 检查 | 实际结果 |
| --- | --- |
| 仓库及暂存错位修复 | `git fsck --full --no-dangling` 退出 0。`a60e852` 是候选提交的祖先。其 7 个纠正文件与 `9502c9a` 对比，逐行内容和出现次数一致，差异为排列顺序。`a4173e4` 至候选提交的源码、测试、脚本和顶层构建配置无差异 |
| 敏感数据检查 | 扫描可从本地引用及引用日志到达的 46 个提交快照、344 个唯一文件对象，复核 11 张已跟踪截图及历史性能日志。11 处密码字面量命中经复核为测试夹具。扫描范围内未发现真实凭据、私钥、用户数据库或构建缓存被提交 |
| 全新 Release 构建 | Ninja 完成 131 步 |
| 完整 CTest | 13 通过、1 失败、0 跳过。耗时 143.11 秒，退出码 8。`cipherchat.offline` 失败，耗时 37.22 秒 |
| 同一二进制定向复跑 | `ledger` 和 `restart` 通过，`recovery` 失败，退出码 1，耗时 37.59 秒 |
| 单独复跑并追踪 Qt 信号 | `recovery` 失败，退出码 1，耗时 26.90 秒，捕获到首条发送结果 `no_prekey` |
| 正式账号路径性能 CTest | `cipherchat.profile_workload` 通过，测试总耗时 19.99 秒，96 条约 1024 字节消息的流量阶段耗时 10,283 毫秒 |
| 独立正式账号专项复跑及旧负载复跑 | 完整回归失败后未启动。旧版 TLS 和旧版 Signal 的 100 客户端、10,000 条消息数据见[历史性能报告](v0.5-performance.md)。正式账号路径的大规模压力测试尚待执行 |

在仓库根目录运行以下命令。验收脚本设置 Visual Studio x64 构建环境，构建后调用 CTest。两个诊断命令沿用该构建的 Release 可执行文件。

```powershell
$env:PROTOC='C:/Program Files/MATLAB/R2025b/bin/win64/protoc.exe'
$env:CARGO_NET_OFFLINE='true'
scripts\acceptance.cmd build\v050-release
$env:Path="$PWD/build/sdk/bin;$env:Path"
./build/v050-release/offline_test.exe ledger restart recovery -o "$PWD/build/v050-release/offline-diagnostic-1.txt,txt"
./build/v050-release/offline_test.exe recovery -vs -o "$PWD/build/v050-release/offline-recovery-trace.txt,txt"
```

失败发生在 [offline.cpp:143](../tests/offline.cpp#L143)。Alice 和新设备完成测试中的身份处理后，测试等待新设备收到第一条消息，实际收到 0 条，预期 1 条。Qt 信号追踪显示 Alice 的首发结果是 `no_prekey`。服务器在预密钥领取返回空结果时发出该错误。客户端发出上线信号前会提交异步上传请求，且此时无需等待服务器确认上传。领取函数也会在数据库事务失败时返回空结果。现有追踪确认了领取失败，尚未区分此次领取时库存为空和目录事务失败。[客户端上线与补充](../src/network/messenger.cpp#L247) · [路由领取](../src/network/secure.cpp#L244) · [目录事务](../src/network/directory.cpp#L73)

未修改业务代码、断言和安全要求。完整首次运行记录保存在本机忽略目录的 `build/v050-release/release-gate-failed.log`，诊断输出另存同目录。含测试状态信号的原始追踪只保留在本机。发布流程在失败处停止。

## v0.5.0 设备恢复专项复验

旧程序在相同证书配置下连续复跑五次，2 通过、3 失败。原 `cipherchat.offline` 入口独立复跑失败，39.61 秒，退出码 8。全部 CTest 顺序复跑为 13/14，217.95 秒，失败入口仍为 `cipherchat.offline`。仅增日志的第二轮追踪中，领取先返回零影响行且无 SQLite 错误，随后两个公钥包才写入数据库。见[根因与改动](v0.5.0-device-recovery-fix.md)。

开发过程中，Rust 直接传播椭圆曲线解析错误时遇到 `E0277`，已在 FFI 桥接显式转换。第一轮故障注入发现 Qt 的数据库连接提交接口会在锁冲突时给出空原生错误码，导致错误被归为 `prekey_storage`。改为用查询接口执行同一个 SQL 事务的 `COMMIT`，原断言未改动。复跑采集到 SQLite 错误码 5，客户端错误为 `prekey_busy`。触发器造成的领取写入失败是错误码 19，仍报告 `prekey_storage`。预密钥写入第二包失败时，恢复事务整体回滚，日志记录错误码 1811。详细内部测试编号见[专项覆盖表](v0.5.0-device-recovery-fix.md#测试覆盖)。

### 修复版 Release 构建与回归

隔离检出的代码和测试提交为 `b2348ffbf8c9486baaf62bb9add4914c591c86c8`。环境为 Windows x64、MSVC 19.51.36256、Ninja、Qt 6.12.1、Rust 1.98.1、libsodium 1.0.22，libsignal 继续固定到原有提交。复用下载缓存，新的构建目录从头编译。Ninja 完成 131 步，退出码 0。

| 验证 | 实测结果 |
| --- | --- |
| 完整 CTest 第 1 轮 | 15 通过、0 失败、0 跳过，168.13 秒，退出 0。设备恢复专项 27.41 秒 |
| 完整 CTest 第 2 轮 | 15 通过、0 失败、0 跳过，150.38 秒，退出 0。设备恢复专项 27.59 秒 |
| 设备恢复覆盖 | 原 14 项 CTest 保留，新增 1 个 CTest 入口。原 `recovery` 及新增的两个 Qt Test 用例共同覆盖 REC-01 至 REC-15 |
| 正式 v0.5 账号专项 | `accounts`、`auth`、`profile_workload` 单独运行，3 通过、0 失败、0 跳过，56.55 秒，退出 0。正式双账号共 96 条 1024 字节正文的消息阶段耗时 14.965 秒 |
| 原失败场景连续复跑 | 按顺序逐次启动新进程，50 次均检查首条消息和认证回执。50 通过、0 失败、0 跳过，耗时范围 13.674–18.442 秒，中位数 14.028 秒。[逐次退出码与耗时](evidence/recovery/recovery-50.csv) |

在隔离检出的项目根目录及 Visual Studio x64 开发环境中，`$env:CIPHERCHAT_DEPS` 指向原工作区的 `build` 目录。该目录提供 Qt 软件开发包和 libsodium。本机 `PROTOC` 指向已核实的 Protobuf 编译器，`CARGO_HOME` 指向原工作区的 Cargo 缓存。

```powershell
cmake -S . -B build/verified -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=$env:CIPHERCHAT_DEPS/sdk" "-DCIPHERCHAT_SODIUM_ROOT=$env:CIPHERCHAT_DEPS/libsodium-1.0.22/libsodium" "-DPROTOC=$env:PROTOC"
cmake --build build/verified
ctest --test-dir build/verified -j 1 --output-on-failure --no-tests=error
ctest --test-dir build/verified -j 1 --output-on-failure --no-tests=error
ctest --test-dir build/verified -j 1 -R '^cipherchat\.(accounts|auth|profile_workload)$' --output-on-failure --no-tests=error
```

首次编译及两轮 CTest 日志分别保存在本机 `build/recovery-evidence/isolated-release-build.log` 和 `isolated-ctest-1.log`、`isolated-ctest-2.log`。

50 次定向运行使用已有 Release 构建目录 `build/v050-recovery-candidate`，每轮重新启动二进制。执行前设置 Qt 路径、`CERT_PYTHON` 和 `CERT_SCRIPT`，值同构建生成的 CTest 环境。下面的命令逐次保留日志和退出码。实际逐轮统计另包含进程壁钟耗时。

```powershell
foreach ($i in 1..50) {
    $name = '{0:00}' -f $i
    $log = "$PWD/build/recovery-evidence/repeat-$name.log"
    & ./build/v050-recovery-candidate/offline_test.exe recovery -o "$log,txt"
    "$name,$LASTEXITCODE"
}
```

### 旧版链路负载补跑

```powershell
python scripts/load.py build/v050-recovery-candidate
python scripts/load.py build/v050-recovery-candidate --counts 100 --parallel
python scripts/benchmark.py build/v050-recovery-candidate --host 127.0.0.1 --counts 2 10 50 100 --rounds 2 --output build/recovery-evidence/fixed-legacy-comparison.jsonl
```

旧版 TLS 的九档及 100 客户端并行档均退出 0，两个 100 客户端档各收 10,000 条，零重复、零断线。并行档 100 个客户端均完成 TCP、TLS 和应用登录，消息阶段 1.751 秒，吞吐 5,711.2 条/秒，P50/P95/P99 为 10.753/43.800/58.778 毫秒。

IPv4 对照两轮共 16 组全部退出 0。两种模式分别收到 32,400 条，零丢失、零重复；旧版 Signal 的 32,400 条均有认证回执。100 客户端档每轮发、确认、接收各 10,000 条。

| 独立测试链路 | 轮次 | 消息阶段（秒） | 条/秒 | P50 / P95 / P99（毫秒） |
| --- | ---: | ---: | ---: | --- |
| 旧版 TLS | 1 | 8.293 | 1205.8 | 40.569 / 62.960 / 77.972 |
| 旧版 TLS | 2 | 8.924 | 1120.5 | 45.787 / 72.992 / 80.439 |
| 旧版 Signal | 1 | 90.589 | 110.4 | 434.767 / 895.188 / 1615.483 |
| 旧版 Signal | 2 | 109.038 | 91.7 | 513.482 / 1199.986 / 1751.717 |

旧链路使用隔离夹具。正式账号专项使用账号鉴权、好友授权及 SQLite 密文队列，单独记录。补跑与开发复验存在时间重叠，以上数据用于回归核对。原始测量保存在本机 `build/recovery-evidence/fixed-legacy-*.jsonl`。

## v0.5.0 发布确认

负责人指定的修复候选 `1fd3a6022996f92d111937322278f6c86a1bbf07` 已有隔离构建及全量回归记录，CTest 15/15、149.01 秒、退出码 0。REC-01 至 REC-15 分布在原 `recovery` 用例和新增设备恢复入口的两个 Qt Test 用例中。50 次定向回归逐次检查新设备首条消息及认证回执。[逐次记录](evidence/recovery/recovery-50.csv) · [恢复专项覆盖](v0.5.0-device-recovery-fix.md#测试覆盖)

发布文档提交产生新的最终候选后，在独立工作树与全新 `build/publish-v050` 目录用上文相同的 Windows x64 Release 参数复验。先运行全部 15 项 CTest，并用 `ctest --test-dir build/publish-v050 -j 1 -R '^cipherchat\.(accounts|auth|profile_workload)$' --output-on-failure --no-tests=error` 单独运行正式账号路径。`main` 快进后，使用相同 Release 二进制复核启动、认证和离线收发。旧版 TLS 和旧版 Signal 负载沿用修复专项的实测记录，正式账号百人压力测试在 v0.5.1 单独进行。

## v0.5.1 开发回归

环境与正式发布复验相同。开发目录为 `build/v051-dev`。首轮编译因新增代码缺少 Qt SQL 错误类头文件停止，补齐后重编。完整开发回归 16/16 通过，191.95 秒。加强过期及恢复的断言后，再运行 `ctest --test-dir build/v051-dev -j 1 -R "^cipherchat[.](storage|history|expiry|offline|device_recovery|panel)$" --output-on-failure --no-tests=error`，6/6 通过，90.03 秒，退出码 0。

| 场景 | 实测检查 |
| --- | --- |
| 保存发件状态之前写盘失败 | 退出失败路径，应用拿不到可发送密文 |
| 保存发件状态之后进程退出 | 子进程退出后恢复同一份密文和消息编号 |
| 收件解密后的保存被拒绝 | 当次没有可显示正文和可发送回执，重新打开原快照后用同一密文恢复。再次重开时缓存回执与之前完全相同 |
| 收件设备保存回执后、发送回执前异常退出 | 子进程直接退出，重启后重投原密文识别为重复，回执编号和密文字节保持一致，历史日志只有一份。发件设备核验恢复出的回执 |
| 历史事务已经写入、设备日志尚在 | 重开时历史只保留一条。显式删除后再次重开仍为空，原待发送密文仍可用 |
| 服务端提交后确认丢失 | 测试在正式本机 TLS 连接上提交后断开，自动重连后的密文字节与原密文相同，收件端只显示一次且认证回执对应原消息编号 |
| 过期边界、查询及迁移 | 到期前仍在队列，达到期限后清理。服务器重启并丢弃自动重传帧后，状态查询仍能确认过期。旧表的密文可通过添加列迁移 |
| 设备换绑 | 旧待投递密文从队列移除，原发件箱记录显示失效。首条新密文、预密钥回滚及退役身份保护继续由 REC-01 至 REC-15 检查 |

原生界面在合成账号的真实 TLS 会话中验证旧消息过期及新建消息。[测试截图](evidence/v051/expired.png) · [性能与完整测量口径](v0.5.1-performance.md)

隔离工作树提交 `f94c7a9c1646add7baa11ff7c4eccb6d077c428a` 在全新 `build/v051-release` 目录完成 135/135 构建步骤与 16/16 项 CTest，耗时 253.67 秒，退出码 0。另在同一构建中运行旧版 TLS 并行握手测试，100 客户端均上线，10,000 条全部接收。旧版 TLS 与 Signal 的单轮 2、10、50、100 客户端对照共 8 组退出 0，各链路收到 16,200 条，零丢失和重复，旧版 Signal 独立核实 16,200 份认证回执。

早期恢复复跑曾因日志级别默认隐藏成功提交信息而被外层验证误判，Qt 用例自身通过。重新开启 `cipherchat.recovery.info=true` 并开始独立记录。与其他负载并行的第 5 轮在 Bob 初次注册上线前失败，未开始设备更换。保留原日志与退出码，原断言及计时未放宽。另一组带初次登录停止原因的 10 轮诊断全部通过，未确认第 5 轮的根因。

正式基线的 100 账号小规模诊断发现迟到保存确认丢失。增加服务器延迟处理屏障，等待客户端实际报告送达结果未知，再释放同一信封并核对服务器保存状态和认证回执。修复后开发目录的六项相关回归全部通过，108.84 秒，退出 0。当前仍需用相同的新负载驱动核查正式矩阵。

### 迟到确认修复后的隔离候选

隔离工作树的程序与测试候选为 `eed687f9a66eead3d9459a3e923748cb951779e7`。在独立新目录 `build/final-v051` 完成 135/135 构建步骤。CTest 16/16，通过原有 15 项和新增的离线过期入口，231.65 秒，退出码 0。此前单独补测的重复通知和到期后原密文拒收在最终过期入口中一并通过。

```powershell
cmake -S . -B build/final-v051 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=$env:CIPHERCHAT_DEPS/sdk" "-DCIPHERCHAT_SODIUM_ROOT=$env:CIPHERCHAT_DEPS/libsodium-1.0.22/libsodium" "-DPROTOC=$env:PROTOC"
cmake --build build/final-v051
ctest --test-dir build/final-v051 -j 1 --output-on-failure --no-tests=error
```

在 Visual Studio x64 开发环境运行这些命令，`CIPHERCHAT_DEPS` 指向已有 Qt 和 libsodium 下载缓存的 `build` 目录。每轮恢复用新进程运行 `offline_test.exe recovery`，指定和 CTest 相同的证书生成脚本与 Python，并设置 `QT_LOGGING_RULES=cipherchat.recovery.info=true`。隔离候选 50 轮全部通过，退出码 0，每轮都核对首条消息、认证回执与预密钥事务成功。单轮 14.600 至 19.226 秒，平均 16.582 秒。完整正式账号五档矩阵及最终候选长测分别记账。[候选逐轮退出码](evidence/v051/recovery-candidate-50.csv)

### 保留的压力与长测记录

- 迟到确认修复前的隔离恢复序列完成 50 轮，49 通过、1 失败，退出码 1。原失败发生在第 5 轮 Bob 初次上线断言，新设备换绑阶段未执行，未观察到原来的 `no_prekey` 故障。[逐轮退出码](evidence/v051/recovery-before-ack-fix.csv)
- 迟到确认修复前的开发产物完成双账号稳定性测试，实际 30 分 8.54 秒。3,440 条常规消息均收到正文、认证解密和已读回执，零重复、零丢失。另有 214 次随机选定客户端的退出、重新登录及离线消息恢复，服务器进程强制终止并恢复 26 次。随机退出使用正式退出流程，网络强制断开由服务器重启覆盖。[原始稳定性数据](evidence/v051/soak-development.json)
- 迟到确认修复前的隔离产物另跑一轮，每客户端独立工作线程，实际 30 分 1.606 秒。4,672 条常规消息全部收到正文、认证解密和已读回执，零重复、零丢失。另通过 291 次离线恢复和 36 次服务器重启，退出码 0。[隔离产物长测](evidence/v051/soak-isolated-before-late-ack.jsonl)
- 包含迟到确认修复的隔离候选完成 30 分 0.062 秒长测，退出码 0。4,960 条常规消息全部已保存确认、已解密并标记已读，零丢失、零重复、零未确认。另完成 309 次离线恢复和 38 次服务器重启。每次检查对应消息编号和完整正文，定期分页读回加密历史。[最终候选长测](evidence/v051/soak-final.jsonl)
- 包含恢复记录的文档提交 `c3cab1a63971dde16156bd41525489eea628fe14` 与全新构建的程序、脚本和测试源码相同。在隔离工作树切到该提交后，16 项 CTest 全部复跑通过，301.08 秒，退出码 0。

### 正式账号满载与系统睡眠

隔离工作树切到 `be1cc98e47cb3d745b1944805e327ae2ed3c7cf4` 后，16 项 CTest 再次通过，215.95 秒，退出码 0。五档三轮原始矩阵共有 30 轮，21 轮整轮通过，另有两轮 v0.5.0 百人基线验证了全部认证收发但报告保存确认缺失。七轮带阶段超时的日志与 Windows 睡眠事件重合，保留原轮次并补测。

| 事件重合的轮次 | 原测试阶段 |
| --- | --- |
| 基线 10 账号第 1 轮 | 注册后退出 |
| 基线 25 账号第 3 轮 | 等待已读回执 |
| 基线 50 账号第 2 轮、基线 100 账号第 3 轮、候选 100 账号第 3 轮 | 等待认证解密回执 |
| 候选 25 账号第 1 轮 | 首次会话 |
| 候选 25 账号第 3 轮 | 账号登录 |

候选的 100 账号独立完整功能验证退出 0，另两轮正式百人配对也均退出 0。三轮各完成 10,000 条正文、保存确认、认证解密和已读，零丢失、零重复、零未确认。独立轮总消息阶段耗时 1,612.452 秒，较短的诊断探测单独记账。[五档性能数据与原始退出码](v0.5.1-performance.md#五档三轮矩阵与系统睡眠)

`4b34bb8` 在隔离工作树复跑 CTest 16/16，192.37 秒，退出 0。之后将保存回执后直接退出的场景加进 [Storage::crash](../tests/storage.cpp)。单独编译 `storage_test` 后运行 CTest 的存储入口，1/1 通过，1.13 秒。再只执行两个退出场景，Qt Test 的两个用例及启动和收尾都通过，383 毫秒。

七个受系统睡眠干扰的轮次全部以相同账号数、每端 100 条、每条 1,024 字节补跑，七个进程均退出 0。补跑的 21:43:40 至 22:39:49 时段，没有发现 Windows 睡眠或恢复事件。最终比较保留两版各三轮每档、各 56,100 条，全部收到认证解密和已读，零丢失、零重复。候选 15/15 通过。基线 13/15 退出 0，两轮百人收发完整，但有共 1,321 条服务器保存确认未被客户端接受，按原断言记退出 3。[完整对照与选样](v0.5.1-performance.md#补测后的完整结果)

### 隔离候选全新 Release 回归

2026-12-11，在独立工作树检出 `e9c9d0597328932f7a0b5bd1da4f44d5d3a2030e`。用 Visual Studio 2026 18.9.2 x64 开发环境、MSVC 19.51.36256、Ninja 和项目锁定依赖，在不存在的 `build/v051-verified` 目录完成 135/135 个构建步骤。顺序 CTest 16 PASS、0 FAIL、0 BLOCKED、0 SKIPPED，165.64 秒，退出 0。`cipherchat.device_recovery` 入口包含 REC-01 至 REC-15。`cipherchat.storage` 同时覆盖发件提交后退出与收件回执提交后退出。

```powershell
$env:CARGO_HOME = "$env:CIPHERCHAT_DEPS/registry"
$env:CARGO_NET_OFFLINE = 'true'
$env:Path = "$env:CIPHERCHAT_DEPS/sdk/bin;$env:Path"
cmake -S . -B build/v051-verified -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=$env:CIPHERCHAT_DEPS/sdk" "-DCIPHERCHAT_SODIUM_ROOT=$env:CIPHERCHAT_DEPS/libsodium-1.0.22/libsodium" "-DPROTOC=$env:PROTOC"
cmake --build build/v051-verified
ctest --test-dir build/v051-verified -j 1 --output-on-failure --no-tests=error
python scripts/load.py build/v051-verified --counts 100 --parallel
python scripts/benchmark.py build/v051-verified --host 127.0.0.1 --counts 2 10 50 100 --rounds 1 --output build/v051-verified/legacy-comparison.jsonl
```

旧版 TLS 并行回归有 100 个 TCP、100 个 TLS 和 100 个临时昵称登录，发出、确认、收到均为 10,000 条，零丢失、零重复、零断线，退出 0。该入口单独使用旧版 TLS 测试服务端。[百人并行原始结果](evidence/v051/legacy-tls-100-parallel.jsonl)

旧版 TLS 与旧版 Signal 的首次对照和复跑均有完整的 8/8 组结果，逐组退出 0。核对首次运行时，首次读取发生在百人 Signal 结果写入之前，最终文件包含第八组。复跑的外层退出码另核对为 0。每轮中，旧版 TLS 和旧版 Signal 各发送并收到 16,200 条，零丢失、零重复。旧版 Signal 核对 16,200 份认证解密回执，其中百人档 10,000 份。[首次运行](evidence/v051/legacy-comparison-first.jsonl) · [复跑](evidence/v051/legacy-comparison.jsonl)

### v0.5.1 发布核查

负责人批准的 `23adbf5305a15311b34cf853c700d35f70bcd959` 在独立 Git 工作树和新目录 `build/v051-candidate` 完成 Windows x64 Release 构建，135/135 步骤、CTest 16/16，166.70 秒，退出 0。发布检查重新按账号数、版本与轮次核对已提交的记录。正式账号原始矩阵有 21 轮退出 0、2 轮基线退出 3、7 轮在系统睡眠期间退出 1，补测只替换后七轮，每轮原规模复跑且退出 0。修正后候选 15/15，基线 13/15，两版各有 56,100 条经认证解密和已读，零丢失、零重复。30 分钟稳定性记录退出 0，设备恢复记录逐轮核对为 50/50。[原始矩阵](evidence/v051/matrix-original.jsonl) · [补测](evidence/v051/matrix-retests.jsonl) · [稳定性](evidence/v051/soak-final.jsonl) · [设备恢复](evidence/v051/recovery-candidate-50.csv)

100 人档吞吐中位数从 15.563 升至 16.386 条/秒。10 人档从 15.167 降至 14.941，50 人档从 14.147 降至 13.841 条/秒。百人档客户端进程写入计数从 16,184.949 降至 10,279.945 MiB。它包含进程输入输出，物理磁盘写入量未测。[完整性能数据](v0.5.1-performance.md#补测后的完整结果)

发布前核对 `Device::seal`、`Device::open`、`Messenger::flushHistory`、`Vault::save` 及 `Storage::crash` 的写入与恢复顺序。收件进程提交后直接退出，原密文重投后恢复的回执使用同一编号和同一密文字节，发件端能核验，历史只保留一份。磁盘写入拒绝与真实物理断电是不同实验。历史临时日志延迟清理后，手动清空历史仍先提交日志清除记录。[测试源码](../tests/storage.cpp) · [历史回归](../tests/history.cpp)

对已批准候选及其本机可达历史检查了 Git 源码对象、路径、提交说明、SQLite 文件头和 PNG 附加数据。37 处密码字面量命中只来自四个测试夹具。视觉复核了历史及本轮测试截图，所见为临时账号、合成消息和测试状态。未发现实际凭据、私钥、恢复码或实际账号数据库。此检查覆盖本仓库证据及常见凭据格式，安全限制仍以项目说明为准。[安全说明](../SECURITY.md)

以下命令用于对包含本记录的最终发布候选重新验证。使用独立工作树、Visual Studio x64 开发环境和原有锁定依赖，`CIPHERCHAT_DEPS` 与 `PROTOC` 按上面的隔离构建配置。

```powershell
cmake -S . -B build/v051-publication -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=$env:CIPHERCHAT_DEPS/sdk" "-DCIPHERCHAT_SODIUM_ROOT=$env:CIPHERCHAT_DEPS/libsodium-1.0.22/libsodium" "-DPROTOC=$env:PROTOC"
cmake --build build/v051-publication
ctest --test-dir build/v051-publication -j 1 --output-on-failure --no-tests=error
ctest --test-dir build/v051-publication -j 1 -R '^cipherchat[.](startup|storage|auth|offline|expiry|panel)$' --output-on-failure --no-tests=error
```

最后一条为 `main` 快进后对同一提交产物执行的发布冒烟测试，覆盖启动、存储、身份认证、离线送达、过期和桌面界面。最终提交和实际退出码保存在发布工作区的本机日志中。

## v0.6.0 群聊开发专项

Windows x64 Release 环境为 Visual Studio 2026 18.9.2、MSVC 19.51.36256、Qt 6.12.1、Ninja 及锁定 Cargo 依赖。从 v0.5.1 建立的 `feature/groups` 先完成签名成员事件、本地受保护的群版本和设备层密文，再加入服务端 SQLite 群成员事务及客户端同步。当前为阶段验证。

```powershell
cmake -S . -B build/v060-dev -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=$env:CIPHERCHAT_DEPS/sdk" "-DCIPHERCHAT_SODIUM_ROOT=$env:CIPHERCHAT_DEPS/libsodium-1.0.22/libsodium" "-DPROTOC=$env:PROTOC"
cmake --build build/v060-dev
ctest --test-dir build/v060-dev -j 1 --output-on-failure --no-tests=error
ctest --test-dir build/v051-dev -R '^cipherchat[.](groups_state|auth)$' --output-on-failure --no-tests=error
```

`180f2b7` 在新的 `build/v060-dev` 目录完成 142/142 个构建步骤。CTest 17/17 通过，173.79 秒，退出 0。包括原有全部 16 个入口及新增群组件入口。正式账号 TLS 鉴权和群专项单独复跑 2/2 通过，30.39 秒，退出 0。之后加入 Messenger 群管理后，`build/v051-dev` 的群专项 1/1 通过，3.79 秒，退出 0。Qt Test 报告 10 通过，包含 8 个业务用例和启动、清理两项。恢复专项入口随 CTest 运行，未重复之前里程碑的 50 轮恢复测试。

保留调试过程。第一轮本地状态测试因构造单项 JSON 数组的方式错误而失败。受限进程中，群 TLS 测试和已有账号 TLS 测试均无法完成环回握手，在允许本机回环的执行环境中复跑通过。客户端专项首次编译缺少 `QSignalSpy` 头文件，补齐后通过。详见[群专项覆盖](v0.6.0-acceptance.md)和[性能测量状态](v0.6.0-performance.md)。

加入客户端群管理同步后的源码提交为 `8cd20a41bfbf9c2016b89991cdee3dc575813366`。用同一 `build/v060-dev` 目录重新构建，执行全部 CTest，结果为 17 通过、0 失败、0 跳过，163.97 秒，退出 0。恢复专项本轮 26.95 秒，群专项 3.80 秒。群专项的 Qt Test 输出为 8 个业务用例通过，另计启动、收尾。[完整 CTest 条目](evidence/v060/ctest.txt) · [群用例结果](evidence/v060/groups-state.txt)

正式账号的私聊冒烟另用 `python scripts/account_load.py build/v060-dev --counts 2 --rounds 1 --messages 100 --output build/v060-account-smoke`。两客户端共发送 200 条，200 条已解密、200 条已读，缺失的服务器保存确认、消息丢失及重复均为 0。包含一次离线和重连，退出 0。测试独立于群数据流。[原始指标](evidence/v060/account-smoke.jsonl)
## v0.6.0 网络群聊补充实测

Windows x64、MSVC 19.51、Qt 6.12.1、Release。在正式账号 TLS 路径使用三个独立状态的客户端。测试覆盖两人双向群发送、成员独立回执、SQLite 入队故障、保持原密文重试、离线重登、群消息到期及撤销。阶段完整构建的 17/17 耗时 167.52 秒。较新的 `cipherchat.groups_state`、`cipherchat.panel` 联合专项通过 2/2，共 28.18 秒。带发布版 v0.5.1 历史库生成的合成数据库再次通过迁移，SQLite 持锁时迁移失败，释放后恢复旧私聊记录。群专项现有 10 个业务方法，加初始化和清理共 12 个 Qt Test 通过条目。

构建采用 `cmake --build build/v060-dev`。专项使用 `ctest --test-dir build/v060-dev -R "^cipherchat[.](groups_state|panel)$" --output-on-failure --no-tests=error`。群组容量测量四档均退出 0。[场景及截图](v0.6.0-acceptance.md) · [四档原始数据](v0.6.0-performance.md)

隔离提交 `d086c2c` 在全新构建目录完成 146/146 步。CTest 为 16/17，232.04 秒。失败项是群同步与桌面接受邀请竞态。修复后，联合专项通过 2/2，31.54 秒。群专项同时运行正式账号恢复、旧设备拒绝、数据库保护历史删除、旧版本帧在成员变更之后到达、以及服务端回滚分页注入。正式账号百人功能回归另计，100 账号各发送 10 条，1,000 条全部解密及已读，退出 0。此轮保留 v0.5.1 的 10,000 条基准作为历史口径。[详细验收](v0.6.0-acceptance.md) · [本轮百人原始数据](evidence/v060/account-100.jsonl)

`ctest --test-dir build/v060-dev -R "^cipherchat[.](groups_state|groups_crash)$" --output-on-failure --no-tests=error` 通过 2/2，33.20 秒。群场景包含真正结束发件子进程和重启正式服务器进程。原始帧在重启后完全一致，服务端离线队列最终只显示一条接收历史，认证回执成功提升发件状态。[常规群专项](evidence/v060/groups-current.txt) · [进程故障专项](evidence/v060/groups-crash.txt)

## v0.6.0 最终发布门槛

负责人批准的起始候选 `503819372742276e7c308de3e0bac59c0d60fb09` 在隔离工作树的全新 Windows x64 Release 构建通过 146/146 步。18 个 CTest 入口全部通过，210.13 秒，退出 0。随后逐项核查 [GROUP-01 至 GROUP-25](v0.6.0-acceptance.md#完整场景状态)。

首轮 20 人容量运行在第 8 条群消息停住，耗时 140.507 秒，退出 1。一名成员发送，17 人离线。第 7 条完成后服务端观察到 133 个正文投递标识，本地仍有 119 份等待确认。提交第 8 条要再预留 19 份，超过本地 128 份限制。原逻辑只发出 `group_history_unavailable`。后续在独立修复分支区分容量和存储失败，保留正式群容量、服务器队列及本地发件箱限制。容量测试分阶段检验真实背压、部分失败、重连及继续发送。[首轮数据](evidence/v060/group-capacity-first.jsonl)

修复提示后的首轮通过了本地容量断言。服务端离线队列达到 118 份，单发送者队列峰值 120 份，隔离的 SQLite 故障只影响一个目标，待重连后重试。该轮在首个离线账号重连处结束，退出 1。同时运行的开发定向回归为 2/3，`groups_state` 到达 30 秒上限，已输出至 `messaging` 通过，运行器在 `migration` 完成前终止。两项原始结果均保留，发布验收仍需串行复跑。[容量复跑](evidence/v060/group-capacity-reconnect-first.jsonl) · [定向回归](evidence/v060/publication-fix-overlap.txt)

重连诊断记录到首个目标的 `connection_timeout`。改用测试证书覆盖的 `127.0.0.1` 后，17 个离线账号全部完成重新登录及离线解密。持续测试完成 100 条逻辑消息、1,900 个正文密文标识以及各端的正文和逐成员已读核对。随后 `wire accounting` 失败，退出 1。该轮有 5,697 次队列消费计时调用，预期三类密文合计 5,700 次。源码审查发现处于等待服务器确认的解密回执会随通用定时清理被丢弃跟踪。修复方案为保留并重试已生成的原回执，等待服务器保存确认后消费正文，新增故意丢弃一次回执的回归场景。[连接诊断](evidence/v060/group-capacity-reconnect-diagnostic.jsonl) · [对账失败轨迹](evidence/v060/group-capacity-wire-first.jsonl)

回执丢失故障注入的首轮，离线队列已经清空，运行器把同一编号的 `consume` 消费帧也计入回执密文对照，产生一次错误的不匹配。修正计数仅检查认证回执的 `group_send`，并在结束时读取整个服务端数据库的未消费条数。[诊断原始记录](evidence/v060/group-capacity-ack-retry-diagnostic.jsonl)

起始候选及可达历史扫描覆盖 90 个提交、610 个 Git 文件对象和 20 个 PNG 文件版本。未发现 SQLite 文件头、私钥或常见服务令牌格式。46 处密码字面量模式均在自动化合成夹具中。发布群聊的四张截图已人工查看，界面内容与测试源码的合成账号及消息一致。此记录只覆盖实际扫描的仓库内容。

```powershell
python scripts/account_load.py <Release 构建目录> --counts 100 --rounds 1 --messages 100 --keep-awake --output build/v060-publication-account
ctest --test-dir <Release 构建目录> -j 1 --output-on-failure --no-tests=error
```

完整 CTest 新增 `cipherchat.group_capacity`。测试使用真实账号注册、好友申请、安全号码核验和 TLS 群聊，记录已确认的正文、回执、预密钥和设备快照指标。队列容量的测试在本地群发件箱边界做明确断言。服务器队列的峰值读自实际 SQLite 投递表。

`5038193` 的独立 Release 产物通过正式账号私聊回归，退出 0。100 个客户端各发出 100 条 1024 字节正文，共 10,000 条。逐条核对账号、消息标识及正文后，得到 10,000 次成功解密、10,000 次认证解密回执和 10,000 次已读回执。丢失、重复、缺失服务器保存确认均为 0。另有一次离线重连通过。消息阶段 1,169.694 秒。运行与定向群测试部分重叠。[完整私聊结果](evidence/v060/publication-account-100x100.jsonl)

修复后的开发 Release 定向构建完成 12/12 步。20 人专项退出 0。三名发送者完成 100 条 1024 字节逻辑消息，1,900 份独立正文密文全部拿到认证解密和已读回执，正文丢失与重复各 0。17 个离线账号重新登录，离线积压峰值 118。单发送者队列峰值 120，客户端容量拒绝 1 次。故障注入后使用原正文密文重试 1 次，使用原认证回执重试 1 次，全库待消费队列最终为 0。同期另跑 `panel`、`groups_state`、`groups_crash`，3/3 通过，53.57 秒，退出 0。[20 人完整指标](evidence/v060/group-capacity-20.jsonl)

最终提交使用独立工作树和全新构建目录运行 18 项原有 CTest 和新增容量专项。最终提交哈希、精确构建日志和退出码由发布运行保存。发布冒烟在确认 `main` 与已经验证的候选完全一致后执行。

## v0.6.1 附件格式专项

在 Windows x64 Release 调用 `cmake --build build/v060-dev --target attachments_test` 后，`ctest --test-dir build/v060-dev -R "^cipherchat[.]attachments_format$" --output-on-failure --no-tests=error` 通过 1/1。Qt Test 的 44 个通过条目包含 42 个数据及业务场景和两项测试框架生命周期。0 至 100 MiB 的合成文件逐字节一致。测试包含密文篡改、长度与顺序错误、错误密钥、错误附件描述、缺失最终标记、取消及 I/O 失败。历史回归与附件传输验收由后续阶段执行。

Windows x64 Release 的附件格式与仓库专项复跑通过 2/2，6.00 秒。仓库专项包括三个 TLS 客户端的权限检查、重开与 SQLite 故障注入、两个正式账号的私聊传输。发送端上传 70,070 字节密文，通过实际 Signal 会话交付测试附件描述，接收端下载后逐字节还原 70,000 字节。记录开发构建期间一次 LNK1104，当时前一轮 CTest 正在使用 groups_test.exe。待测试退出后串行重建通过。此前定向回归 6/6，包括设备恢复、账号认证、群状态及进程崩溃专项，96.74 秒。

## v0.6.1 传输与桌面候选

早期提交 1ef66d9 在独立 Release 构建通过当时的 21/21，耗时 1010.69 秒。后续测试新增 20 人附件和 100 MiB 传输两个入口。Windows 早期导出失败与临时文件句柄有关，改用 QTemporaryFile::rename 后导出和拒绝覆盖通过。容量测试初版引用未定义的 page，改用 groupHistory。开发目录执行 cmake --build build/v060-dev 和 ctest --test-dir build/v060-dev -j 1 --output-on-failure --no-tests=error 并分批用 -R 选择入口。desktop、attachments_format、panel、attachments_storage 四项通过，30.56 秒。attachments_capacity 和 attachments_large 两项通过，97.61 秒。增加设备替换断言后单跑 attachments_storage 通过，8.33 秒。各轮检查点不同，不能相加当作最终全量结果。[专项证据与人工步骤](v0.6.1-acceptance.md)

## v0.6.1 桌面复验（开发构建）

Windows 11 x64、MSVC 2022 ABI、Qt 6.12.1，Release，合成数据。见 [矩阵](v0.6.1-refinement.md) 与 [性能](v0.6.1-performance.md)。在 VS x64 环境执行 cmake --build build/refine-dev --target panel_test desktop_test、ctest --test-dir build/refine-dev -R "panel|desktop" -j 1 --output-on-failure，2/2，27.66 秒。设置 CIPHERCHAT_NATIVE=1、CIPHERCHAT_MOSAIC=1 测试真实 Windows 对话框及默认群头像。V061_EVIDENCE、V060_EVIDENCE、V05_EVIDENCE、V051_EVIDENCE 和 E2EE_EVIDENCE 指向已创建的截图目录。格式及存储 2/2，17.47 秒。独立 filebench 1/1，24.74 秒。并行负载与故障详见性能记录。最终候选另在隔离工作树串行复跑，原始输出随验收单提供。本条不预记最终结果。

隔离候选 aa861d4 曾在 panel 的拖入断言失败，原始日志保留在 build/refine-final.log。e0c63cf 修正测试与弹窗生命周期的同步。无截图复现和复测见 [矩阵](v0.6.1-refinement.md)。正式候选的逐项结果见随附的独立构建日志 build/refine-verified.log。

## v0.6.1 · 2026-12-13 发布前证据

- e03666d 独立工作树 v061-verified，Windows x64、MSVC、Ninja、Release。cmake --build build/v061-release -j 6 后执行 ctest --test-dir build/v061-release -j 1 --output-on-failure --no-tests=error，24/24，1171.09 秒。下述结果对应代码候选，文档提交后的运行单独保存日志。
- attachments_format 覆盖原 42 个场景。attachments_storage 覆盖授权、换绑、重试与重启导出。panel 覆盖会话混排、置顶、未读与回执。filebench 两轮 100 MiB 上传 6247/7821 ms，认证下载 9563/10098 ms。进程写入计数不能代表物理磁盘写入量。
- group_capacity 的 20 人 100 条逻辑消息对应 1900 份密文、1900 次认证解密和 1900 次已读，丢失和重复历史均为零。attachments_capacity 一份 1 MiB 文件，19 份信封，19 次认证导出。
- 另核 build/refine-load/results.jsonl 开发阶段正式账号路径，100 人各 100 条，发送、解密、送达、已读均为 10000，丢失及重复均为零。此负载不计入上述 24 项。
- 保留并行 21/23、串行 23/23、aa861d4 首次隔离 23/24 及 e0c63cf 等待弹窗实际开闭事件后连跑 3/3 的[故障与视觉记录](v0.6.1-refinement.md)。串行成功不能排除并行负载下的超时。

## v0.7.0 隐私加固开发验证

Windows x64 Release，Qt 6.12.1，MSVC，原构建目录 build/refine-dev。见 [SEC-01 至 SEC-11](v0.7.0-acceptance.md) 和 [原始数据](evidence/privacy/)。

- 旧版与新版桥接库执行 python tests/migrate.py <v061-dll> <v070-dll> 通过，保留身份及会话并拒绝损坏快照。异步认证后曾出现 5/6 通过，offline 在检查 aliceWire 时过早取样。改为监听 authenticated 事件后复测 5/5 和 3/3，保留 privacy-recovery-fail.txt。空闲锁定和重复上传专项复测 2/2。
- 909b4c7 上运行 python scripts/account_load.py build/refine-dev --counts 100 --messages 100 --rounds 1 --output build/privacy100 --keep-awake，退出 0。正式账号分批登录，正文 1024 字节，发送、解密、送达回执、已读各 10000，丢失和重复均 0。送达 P50/P95/P99 为 3.191/5.393/6.056 秒，已读 P95 为 8.373 秒。results.jsonl 中 write_bytes 为进程计数。
- 9335bae 上运行 python scripts/account_load.py build/refine-dev --counts 2 --messages 10 --soak 1800 --rounds 1 --output build/privacy-soak --keep-awake，退出 1。2026-12-13 Windows Kernel-Power 506/507 事件为 21:55:37 和 22:52:16，22:52:17 等待回执失败。保留 soak-failed.*，不能证明待机后能可靠恢复。
- 仅将输出改为 build/privacy-soak2 后重跑，退出 0，计时 1804.186 秒，发送、解密、送达和已读各 7960，丢失、重复、未确认均 0，重连 397 次，服务器重启 49 次。详见 soak.jsonl。两项负载在开发目录单独运行，与最终隔离 CTest 分开统计。

## 2026-12-14 群稳定性调查（非发布验收）

详见[完整记录](v0.7.0-group-stability.md)。原版及候选各 5/5，修订后的混合容量 10/10。python scripts/account_load.py build/refine-dev --counts 100 --messages 100 --rounds 1 --output build/fixed100 --keep-awake 退出 0，[百人结果](evidence/stability/private.jsonl) 10000 送达和已读，0 丢失及重复。私聊 1800 秒复测启动后尚未收集最终结果。

增量构建使用 build/refine-dev，cmake --build build/refine-dev -j 5 --target group_capacity groups_test panel_test account_load。首轮 panel 新断言错误已保留在 build/locked-group-red.txt，修正后 9/9。后续在私聊测试占用动态库时，复制运行库失败，见 build/mixed-extra.log。改为使用 Ninja 生成的两个测试程序编译与链接命令，复用已加载运行库。ctest --test-dir build/refine-dev -R cipherchat.group_delay 通过（21.16 秒），cipherchat.ffi 通过（5 个 Rust 用例）。未将这些结果视作全新 Release 或双轮回归。

## v0.7.0 最终复核 · 2026-12-14

保留前两轮 24/25、23/25、重连超时、待机中断及后续 25/25。见[专项证据](v0.7.0-group-stability.md)。十轮共 1000 条群消息，19000 份认证投递及同数已读，丢失与历史重复均为零。百人私聊一万条沿用既有结果。14:11 私聊长测结果文件为空，不计通过，不阻塞发布。未跑可选单进程长测。

最终验证使用独立工作树，Windows x64 MSVC、Ninja、Release，cmake --build 构建并行度 6，ctest -j 1 --output-on-failure --no-tests=error，原 25 项加 cipherchat.group_delay。仅跑一次，执行结果另存日志及通过后的附注标签。

## v1.0.0 课程交付候选

v0.7.0 附注标签补记私聊长测完结，10160 条发送、送达及已读，重连 507 次，服务重启 63 次，无丢失重复。该数据仅作历史引用。独立审计取消。

候选以 scripts/release.cmd 执行一轮全新构建与串行 26 项 CTest。另用 scripts/portable.cmd 打包、demo.cmd 本地演示。结果在候选提交之后写入独立交付记录，不能用历史结果代替。

## 桌面方案 B · ae93580

Windows 11 x64、Qt 6.12.1、MSVC、Ninja、Release。使用现有 build/refine-dev 开发构建目录。配置参数见本机 build/B.cmd，常规环境见 [构建指南](BUILD_GUIDE.md)。

```powershell
cmake --build build/refine-dev -j 5
ctest --test-dir build/refine-dev -j 1 --output-on-failure --no-tests=error
$env:QT_SCALE_FACTOR="1.5"
ctest --test-dir build/refine-dev -R '^cipherchat.panel$' --output-on-failure
```

完整构建成功，串行 26/26 通过，1502.88 秒，其中 group_capacity 1007.47 秒，panel 27.45 秒。单独缩放测试在另一进程运行，panel 1/1 通过，23.45 秒，Qt Test 统计含初始化与清理共 9 通过、0 失败、0 跳过。[缩放截图](ui-review/round4/scaled.png)。本地日志 build/B5.log、build/Bdpi.log。未另跑百人压力测试或安全审计。

[四轮窗口记录](ui-review/windows.md) 保留首轮自动化通过但气泡裁切的现象。早期 QML 扫描发现分号语法问题，已修正。tests/panel.cpp 增加气泡范围、上下文菜单事件、Esc、Shift+F10 与键盘回复、置顶和静音读回、资料弹窗可见性断言。src/network/window.cpp 锁定切换会暂停面板、隐藏顶层窗口再重新显示锁屏。真实系统锁屏、输入法候选、剪贴板、边缘菜单、超长历史锚点及跨屏缩放待实机人工验收。开发测试不等同于发布验收。

## 桌面连接专项 · Windows 11 / Qt 6.12.1 / Release

在原开发构建目录重新配置空 CIPHERCHAT_CA，执行以下命令。

```powershell
cmake --build build/refine-dev -j 5 --target panel_test cipherchat network_test desktop_test
ctest -R "cipherchat[.](panel|desktop|network|startup)$" --test-dir build/refine-dev -j 1 --output-on-failure --no-tests=error
```

本机 build/Bnet2.log 记录 startup、network、desktop、panel 4/4 通过，共 53.37 秒。panel 含初始化和清理共 10 项通过。PanelTest::connections 在临时目录生成两套 CA，驱动首次未配置弹窗、自定义连接注册、销毁并重建 Panel 和 QML 引擎、恢复连接参数及用户名、密码为空、恢复默认、证书文件缺失、错误根、过期叶证书拒绝以及可信资源登录。重建使用同一测试进程，未验证系统重启。测试用 rcc 临时注册演示公钥资源，退出时注销。另在 build/ca-preview 用合成 CA 配置并执行 cmake --build build/ca-preview --target cipherchat_deployment，资源编译成功，路径为 :/trust/ca.pem。未打包或部署 Azure 客户端。未重复全量负载测试。

[实际窗口截图](ui-review/connection/)

## 桌面界面与日常操作 · refactor/desktop-premium-ui

Windows 11、Qt 6.12.1、MSVC x64、Ninja Release。基于 f550d1f，界面与测试到 f918a8c，打包工具到 81725bf。见 [离线实图](ui-redesign/index.html)、[验收方法与操作数](ui-redesign/acceptance.md)、[失败与逐轮对照](ui-redesign/iterations.md)和[滚动测量](ui-redesign/performance.md)。本节记录工作目录中的预验收。最终含文档提交的完整回归、可执行文件与压缩包校验结果由本机交付目录单独记录。

~~~powershell
cmake --build build/premium -j 6 --target visual_test cipherchat cipherchat_test panel_test desktop_test journey_test
./scripts/visual-matrix.ps1 -Stage dpi-final
$env:CIPHERCHAT_NATIVE='1'
$env:CIPHERCHAT_MOSAIC='1'
ctest --test-dir build/premium -j 1 -R '^cipherchat\.(startup|desktop|visual|ui_exit|ui_files|journey|panel)$' --no-tests=error --output-log build/ui/dry-final/tests.log
~~~

- dry-final 串行 7/7 通过，144.23 秒。含实际 Windows 另存为窗口的建议文件名验证。双端通讯走临时证书与本地临时服务器。两个合成账号完成好友申请、设备核对、私聊与群聊、文件保存和群过期重发。24 次快速切换没有空白，12 条全部送达。
- 另测 walk-38，4/4 通过，84.48 秒。第 38 轮修复双人群遮字后，先复查 270 张画面和动作帧，再看 120 张尺寸与主题组合和 150 张系统缩放下的显卡画面。每档 24 张的捕获像素均等于逻辑尺寸乘以缩放倍数。qa-d1 显卡 6/6，另有启动、桌面、面板 3/3，qa-d2 显卡 11/11。帧间隔和进程工作集见性能记录。
- 阶段内出现过输入法回车、测试保存路径、过期重发目标变化、界面残留、异步图片和窗口超时等问题。已修复可复现的问题，未对所有历史超时归因。未放宽时限。保留原记录，不用后一次成功覆盖前一次失败。
- 预演包 preview-recheck.zip 共 31,552,174 字节。解压后 1,555 个文件，移除开发套件路径，正常与减少动画的启动冒烟均退出 0。该记录用于验证脚本，交付包另行从干净目录生成。
- 固定场景与真实双端分开看，测试依赖本机临时资料。真实中文输入法、辅助技术、跨显示器和新电脑环境仍需人工复核。未安排额外百人和长期测试。

### 2026-12-25 · 群消息超时的复现与定位

- 第一次干净目录构建为 `dbf5aaa08dc0968fb95534a75093fd38c355bae7`，本地分支 `refactor/desktop-premium-ui`，独立源码 build/q1。Windows x64 的 CMake Release 构建 195/195 完成。执行 `ctest --test-dir build/bp1 -j 1 --output-on-failure --no-tests=error --output-log build/clean-tests.log`，27/30，1967.70 秒，返回 8。群状态、延迟消息和重启恢复分别超时 33.15、30.04、45.11 秒。20 人群与群文件用例通过。保留首次结果。
- 观察到群聊测试的事件循环存在数秒采样空档。普通计时与精确定时交替对照、失败步骤见[性能与渲染](ui-redesign/performance.md)。按桌面客户端的 500 毫秒周期统计群聊测试事件间隔，补充收发阶段和延迟场景的独立结果文件。没有改变产品、测试判定、收发重试或时限。
- 执行 `cmake --build build/premium -j 6 --target groups_test` 编译成功。执行 `ctest --test-dir build/premium -j 1 --no-tests=error -R '^cipherchat\.(groups_state|group_delay|groups_crash|attachments_storage|attachments_large)$'`，5/5，88.11 秒。随后在相同条件用 `-R '^cipherchat\.(journey|groups_state|group_delay|groups_crash)$'`，4/4，78.40 秒。日志目录 build/ui/inspect-g7 和 inspect-g8。后续新候选在独立目录从头构建并做完整回归，结果和压缩包校验值随本机交付物记录。

### 2026-12-25 · 第二次完整回归和设备恢复

- 提交 `8a67ff44c5cf06a4c4a8a11fb982a5460efc48b0` 在干净源码 build/q2 和空目录 build/bp2 使用同一套 x64 工具链，195/195 步完成。执行 `ctest --test-dir build/bp2 -j 1 --output-on-failure --no-tests=error --output-log build/second-tests.log`，29/30，1882.72 秒，返回 8。群状态、延迟消息和重启恢复分别在 25.16、19.38、13.33 秒通过。设备恢复在原 tests/offline.cpp 第 287 行等候子进程提交申请时超过 5 秒断言，单项用时 16.54 秒。第一轮的同一项 33.97 秒通过。
- 在本机临时目录拆分测量。恢复流程四组各 4/4。另用不联网的进程对照，连续启动 16 次，模拟空闲后 32 次。有 5 次在建立安全连接对象时耗时超过 1 秒，最长 6284 毫秒。此阶段不接入网络，不能反推线上连接耗时。方法、数据及局限见[性能记录](ui-redesign/performance.md)。
- 设备恢复和群聊测试共用与 Windows 桌面一致的事件间隔采样，记录进程启动、提交、到达、回滚和后续送达。保留业务逻辑、证书校验、原断言和原超时。执行 `cmake --build build/premium -j 6 --target offline_test groups_test` 成功。执行 `ctest --test-dir build/premium -j 1 --no-tests=error -R '^cipherchat\.(device_recovery|groups_state|group_delay|groups_crash|journey)$'`，5/5，129.52 秒。日志 build/ui/inspect-r5。
- 接着用同一命令改为 `-R '^cipherchat\.(offline|device_recovery|profile_workload|expiry|attachments_large|attachments_storage)$'`，6/6，181.97 秒。日志 build/ui/inspect-r6。两组设备恢复从提交测试输入到观察到换机申请都为 2282 毫秒。后一次计时器启动本身用去 2188 毫秒，已计入总耗时。完整候选回归与定向测试分别统计。

### 2026-12-25 · 第三次完整回归与外观复核

- 提交 `054968ca440a9f2720efa400ce6d751781657fab` 使用干净源码 build/q3 和空构建目录 build/bp3。在 165.409 秒内完成 195/195 步。执行 `ctest --test-dir build/bp3 -j 1 --output-on-failure --no-tests=error --output-log build/third-tests.log`，2026-12-25 本地时间 04:18:55 至 04:51:40，30/30 通过，1965.33 秒。设备恢复 30.11 秒，启动采样计时器耗时 3268 毫秒，从提交到收到申请 2270 毫秒。故意触发数据库回滚的三个警告均保留。群状态、延迟接收和群重启分别用时 19.01、19.10、13.34 秒。包含常规 20 人群检查 1372.29 秒，没有另外做百人或长时间专项。六个窗口测试日志均无 Qt 警告。双端切换 24 次共 661 毫秒，0 次空白，12 条消息全部收到用时 920 毫秒。
- 解压后实测登录页开销和设置操作。第 39 轮 `f47c33fdb22cf2ec8911cedb86f47ac9ad0056cb` 按栏目建立设置页，外观开关、壁纸增加整行和键盘入口。原有隐私关闭用例继续确认关闭只发生一次。执行 `cmake --build build/premium -j 6` 及[分场景脚本](ui-redesign/acceptance.md)。试改期间有两次焦点测试失败，一次慢放发现亮边。修复后定向检查 6/6，启动、桌面、面板 3/3。五档缩放各 3/3。单独软件绘制检查 5/5。
- 此后两次实机复查覆盖 275 和 276 张窗口截图。使用 Windows 平台的 Qt 图形界面，系统 150% 缩放。包括 120 个窗口与缩放场景，逐一匹配捕获尺寸。另有双端、启动、桌面、面板 4/4，83.72 秒，44 条操作计数与前一轮一致。组合录制有一个帧间隔为 42.309 毫秒。单独做两组各 6 次滚动，2375 个间隔均未超过 33.34 毫秒。
- 串行执行 `ctest --test-dir build/premium -j 1 -R '^cipherchat\.(startup|desktop|visual|ui_exit|ui_files|journey|panel)$' --no-tests=error --output-log build/ui/dry-39/tests.log`，7/7，132.96 秒。两端切换 24 次无空白，12 条消息全部收到。测试脚本使用合成资料，保留故障和输入法模拟的边界。含文档的候选随后另做干净构建与完整回归，结果随本机报告交付。

### 2026-12-25 · 第四次完整回归与连续保存修复

- 在独立干净目录 build/q4b 以提交 `6a8034eaf725bbb48f196b72f75c43258c535ec0` 构建 build/bp4b，Release 195/195，163.961 秒。执行 `ctest --test-dir build/bp4b -j 1 --output-on-failure --no-tests=error --output-log build/fourth-tests.log`，29/30，1975.71 秒。设备恢复、群状态、延迟接收与重启均通过。第 21 项双端运行到连续保存文件时，原点击位置落到按钮之外，13.41 秒失败。
- 在 build/premium 复现消息区高度缩小再恢复的 44 像素落差。第 40 轮 `cae91a27983442177daa585fa6af7f272d868f91` 修复进度提示挤动内容的问题。150% 软件绘制由 86 次采样最大 44 变为 84 次采样最大 0，另测显卡五档 162 次位移均为 0。关闭截图的本机双端在 100%、200% 各通过一次，用例 32.25、27.65 秒。系统 150% 串行测试 dry-40 通过 7/7，125.75 秒。保留原断言和超时，增加位置变化日志和自动检查。
- 第 41 轮 `af7dda79e3219819bd4a62b9d30934f7b684dc9a` 区分当前和其他聊天的传输，准备新文件时清除上一份的百分比。原面板测试增加上传、保存和重登验证。过期样例用等长合成邀约，原状态、时刻与重发断言保留。执行 `cmake --build build/premium -j 6` 后使用 [视觉脚本](ui-redesign/acceptance.md) 合测 elsewhere 与 downloads。软件绘制和五档显卡缩放分别 4/4，最长 16.024 秒。位置采样合计 243 次，最大位移 0。
- Windows 11 主屏 150%，dry-41 设置 CIPHERCHAT_NATIVE、CIPHERCHAT_MOSAIC 和独立的 V051_EVIDENCE，串行执行 `ctest --test-dir build/premium -j 1 -R '^cipherchat\.(startup|desktop|visual|ui_exit|ui_files|journey|panel)$' --no-tests=error --output-log build/ui/dry-41/tests.log`，7/7，141.91 秒。视觉、退出与隐私、附件与设置、双端、面板分别 16、7、7、3、10 项，无跳过和界面警告。24 次切换无空白，连续输入 12 条到全部收到 986 毫秒。
- 完成两组视觉与业务复查。第一组 293 张，真实双端等 4/4，79.96 秒。第二组 292 张，含 120 个完整窗口及缩放场景。两组的测试项目、时长和观察结果见[验收记录](ui-redesign/acceptance.md)。另取 150% 的 10 组连续帧，6/6，39.112 秒。放大核对了发送、送达和已读。附件的正常进度没有造成下一行的按钮位移。
- 关闭录像后在 100% 与 150% 运行两组各六次的历史滚动，均为 8/8。共 2347 个间隔，最长 24.1299 毫秒。组合录制另有一次 38.0581 毫秒。详见[性能对照](ui-redesign/performance.md)。将含文档的候选在干净目录重新编译和执行全套回归，单次报告和提交号随本机交付目录保存。
