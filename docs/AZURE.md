# Azure 私人测试服务器运维

这套方案只用一台已有的 Ubuntu 24.04 x86-64 虚拟机。客户端是 Windows 11 x64。当前部署使用公网 IPv4、TCP 18443 和单独的私有证书签发机构（CA）。终端之间继续使用 Signal 协议。测试人员请先读[客户端说明](azure-client.md)，管理员可查[实测记录](TEST_REPORT.md)。

## 日常操作

打开 Azure 门户，选中虚拟机，在 **操作 → 运行命令 → RunShellScript** 粘贴需要的一条命令。门户中的脚本以管理员身份运行。不能在脚本、输出或截图中放私钥、口令、令牌或真实聊天内容。[Azure 运行命令说明](https://learn.microsoft.com/en-us/azure/virtual-machines/linux/run-command)

| 目的 | 门户中的命令 | Windows 管理脚本参数 |
| --- | --- | --- |
| 查询当前状态 | `systemctl status cipherchat --no-pager` | `Status` |
| 确认开机启动 | `systemctl is-enabled cipherchat` | |
| 启动 | `systemctl start cipherchat` | `Start` |
| 停止 | `systemctl stop cipherchat` | `Stop` |
| 重启 | `systemctl restart cipherchat` | `Restart` |
| 最近 50 条日志 | `journalctl -u cipherchat -n 50 --no-pager` | `Logs` |
| 本次开机日志 | `journalctl -b -u cipherchat --no-pager` | |
| 核对监听进程 | `ss -lntp 'sport = :18443'` | |
| 检查磁盘和日志占用 | `df -h / && journalctl --disk-usage` | |

正常结果应包含 `active (running)`、`enabled`、`chat_server`。手动停止会让聊天离线，开机自启选项仍保留。异常退出后 systemd 等 3 秒自动重启，60 秒最多尝试启动 5 次。反复失败时先查日志、磁盘、证书和监听地址，解决原因后执行 `systemctl reset-failed cipherchat && systemctl start cipherchat`。日志交由系统 journal 轮转，服务每 30 秒最多记录 60 条，未修改整机的日志保留规则。[systemd 服务管理](https://freedesktop.org/software/systemd/man/latest/systemd.service.html)

在部署分支根目录用 PowerShell 7.5 或更新版本运行以下命令。`Check` 只需已配置的本地文件和可访问的聊天端口。其余动作要求 Windows 原生 OpenSSH 能访问 22 端口，且管理员可使用免交互 sudo。

~~~powershell
$site = "$env:LOCALAPPDATA\CipherChat-Azure"
.\scripts\azure\manage.ps1 Check -Bundle "$site\CipherChat-Linux-x64"
.\scripts\azure\manage.ps1 Status
.\scripts\azure\manage.ps1 Logs
ssh.exe -F "$site\ssh.config" cipherchat-vm
~~~

本次使用的代理出口能连聊天端口，但到 22 的连接在 SSH 握手前关闭。已核验虚拟机本机的 SSH 服务。若仍无法连接，直接用上表的门户入口，或换用能访问 22 且已获准的固定出口。不要把 18443 用作常驻管理端口。任何临时管理监听都必须在启动聊天前退出。

## 网络边界

在 **虚拟机 → 网络设置 → 网络安全组（NSG）→ 入站安全规则** 检查两条允许规则。源端口选任意，协议选 TCP，目标为这台虚拟机网卡的私有 IPv4 单地址，优先级可用 120、130，避开已有规则。Azure 入站规则按地址转换后的私有地址匹配。[微软网络安全组说明](https://learn.microsoft.com/en-us/azure/virtual-network/network-security-groups-overview)

| 源地址 | 目标端口 | 用途 |
| --- | --- | --- |
| 管理员实际固定出口 /32 | 22 | 仅用管理员密钥的 SSH 管理 |
| 管理员和获准测试出口，各自 /32 | 18443 | 加密聊天、群聊、附件共用 |

保留公网默认拒绝。既有规则若允许任何来源访问，应先审查并收窄。不要为 SQLite、运维面板、开发工具或明文协议开端口。Linux 防火墙 UFW 也按以上来源和端口限制，默认拒绝入站。`sudo ufw status numbered` 可查看现有规则。只有获得授权后，才在两层同时增加测试人员的单个出口。UFW 命令是 `sudo ufw allow proto tcp from "$tester" to "$nic" port 18443`，撤销时把 `allow` 改成 `delete allow`。先用 `ip -4 addr` 核对 `nic`。不要对测试人员开放 SSH。

本次仅批准一个出口。网络限制识别的是公网出口，同一代理或网络出口的其他人也可能发起连接。应用没有邀请码，建议使用本人独占的出口并限制测试时间。更换管理出口时先从已登录的门户核对新地址，在两层增加经批准的规则，验证新连接后再撤销旧地址。避免关闭唯一管理通道。

## 配置和资料

- Windows 管理员私有目录约定为 `%LOCALAPPDATA%\CipherChat-Azure`，下文写作 `$site`。仅授权本人和必要系统主体访问。把[脱敏模板](../scripts/azure/azure.example.json)复制到仓库外命名为 `azure.local.json`。`Address` 是公网 IPv4，`Interface` 是网卡私有地址，`Admin` 是管理员出口 IPv4，`Port` 固定为 18443。`azure.txt` 只写公网 IPv4。不要把这个目录整体交给别人。
- `ssh.config` 和 `known_hosts` 保存管理员登录参数与核验过的 SSH 主机公钥。SSH 私钥保留在原受保护位置。`issuer.dpapi` 存放 Windows 数据保护接口（DPAPI）加密的 CA 私钥，只能在受信任的原用户环境下使用。`server.csr` 是待签名请求。`ca.pem` 和 `server.pem` 分别是公开根证书和公开服务器证书。二者可校验，后者也含实际地址。
- 虚拟机以禁止交互登录的 `cipherchat` 账号运行。`/etc/cipherchat/listen.env` 只由管理员读取。`/etc/cipherchat/server.key` 由虚拟机本机生成，属主 root，服务组只读，权限 0640。二进制文件在 `/opt/cipherchat/releases/`，`current` 指向当前版本。
- `/var/lib/cipherchat` 位于持久系统盘，权限 0700。`accounts.sqlite` 存放账号、好友、公开密钥、群成员记录和离线密文。`attachments/index.sqlite` 和同目录密文文件共同组成附件存储。数据库权限 0600。离线密文和附件各有 7 天的有效期，收到回执后对应待投递密文可提前清除。重启不会延长有效期。服务端仍可看到账号、关系、时间、大小等元数据。
- Windows 的 Azure 与本机启动方式在设备资料根目录下分别使用 `azure` 和 `local` 子目录，连接设置随资料保存。不要删除或复制真实设备资料来测试。公开包以外的本地构建目录、证书、配置、日志、数据库、备份和真实地址都应留在 Git 之外。

## 新服务器复现

已运行的主机请直接跳到更新部分。以下只适用于专用的 Ubuntu 24.04 x86-64 主机。初装按顺序执行，涉及网络的操作先得到所有者许可。

### 一、核对 SSH 主机

在 Azure 门户运行 `ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub -E sha256`，拿到来自管理平面的主机指纹。Windows 上用 `ssh-keyscan.exe -t ed25519 $vm` 将候选公钥写到新的临时文件，再用 `ssh-keygen.exe -lf $candidate -E sha256` 核对。逐字相同后才能将该公钥保存为专用的 `known_hosts`。扫描本身无法确认身份。若已有文件，先核对原记录，不要自动覆盖或接受变更。[微软 Windows SSH 指南](https://learn.microsoft.com/en-us/azure/virtual-machines/linux/ssh-from-windows)

私有 `ssh.config` 使用如下结构，替换占位符，路径用正斜线。`IdentityFile` 指向已有私钥，无需复制正文。文件系统权限应只允许密钥本人和必要系统主体访问。

~~~text
Host cipherchat-vm
    HostName <PUBLIC_IPV4>
    User <ADMIN_USER>
    Port 22
    IdentityFile "<ABSOLUTE_KEY_PATH>"
    UserKnownHostsFile "<ABSOLUTE_KNOWN_HOSTS_PATH>"
    GlobalKnownHostsFile NUL
    StrictHostKeyChecking yes
    HostKeyAlgorithms ssh-ed25519
    UpdateHostKeys no
    IdentityAgent none
    IdentitiesOnly yes
    BatchMode yes
    PasswordAuthentication no
    ForwardAgent no
    ConnectTimeout 12
~~~

### 二、构建 Linux 安装包

在内存充足的同架构 Ubuntu 24.04 构建机使用官方软件源。实际使用本地容器，无需在 1 GiB 虚拟机上编译整个 Rust 依赖树。服务只链接 Qt Core、Network 和 Sql，不构建图形界面。构建环境的 Qt 开发包会带入其他基础库，虚拟机只需运行库。

~~~bash
sudo apt-get update
sudo apt-get install --no-install-recommends build-essential cmake ninja-build pkg-config git ca-certificates python3 openssl protobuf-compiler qt6-base-dev libqt6sql6-sqlite libsodium-dev
rustup toolchain install 1.98.1 --profile minimal
RUSTUP_TOOLCHAIN=1.98.1 JOBS=4 bash scripts/azure/build.sh
~~~

通过[官方 Rustup](https://rustup.rs/)安装工具链。脚本使用 `Cargo.lock` 和 `--locked`，默认单任务，示例的四路并行仅用于本地构建机。首次构建需要访问指定的上游源码和软件包。脚本执行监听与证书测试，再对安装目录里的程序复验。最后的 `Bundle` 行给出待传目录。把这一个目录中的七个文件放入 Windows 私有目录下的 `CipherChat-Linux-x64`。在管理员电脑和虚拟机间传送时使用已核验主机密钥的 SSH 通道。

### 三、准备账号、防火墙和证书

在 Windows 管理机上，将变量设为本次配置，先创建一个新的上传目录。若目录已有内容应先检查，避免覆盖历史版本。以下各组命令每步成功后再继续，遇到非零退出码先排查。

~~~powershell
$site = "$env:LOCALAPPDATA\CipherChat-Azure"
$cfg = "$site\ssh.config"
$info = Get-Content -Raw "$site\azure.local.json" | ConvertFrom-Json
$vm = $info.Address
$bundle = "$site\CipherChat-Linux-x64"
ssh.exe -F $cfg cipherchat-vm 'umask 077 && mkdir cc-first'
scp.exe -F $cfg -r $bundle cipherchat-vm:cc-first/
ssh.exe -F $cfg cipherchat-vm
~~~

在虚拟机上安装运行库，确认上传文件来自本人构建。下列 `admin` 和 `nic` 分别换成已批准的管理员公网出口和虚拟机私网地址。防火墙脚本只用于尚无 UFW 规则的新主机，执行前保持当前 SSH 会话，另开一个连接验证后再关闭。

~~~bash
sudo apt-get update
sudo apt-get install --no-install-recommends libqt6core6t64 libqt6network6t64 libqt6sql6t64 libqt6sql6-sqlite libsodium23 libssl3t64 openssl ca-certificates ufw python3
cd ~/cc-first/CipherChat-Linux-x64
sha256sum -c --strict SHA256SUMS
sudo bash prepare.sh
admin='<ADMIN_PUBLIC_IPV4>'
nic='<VM_PRIVATE_IPV4>'
sudo env SSH_CONNECTION="$SSH_CONNECTION" bash firewall.sh "$admin" "$nic"
sudo cat /etc/cipherchat/server.csr > ~/cc-first/server.csr
sha256sum ~/cc-first/server.csr
~~~

Windows 只取回签名请求（CSR），核对 SHA-256 与上一步一致。`-Initialize` 只在首次创建根证书时使用。签发脚本核验请求签名，并将公网 IPv4 写入服务器证书的使用者备用名称（SAN）。服务器私钥保留在虚拟机，CA 签名密钥保留在 Windows。公开根证书不需要装到 Windows 系统信任库。

~~~powershell
scp.exe -F $cfg cipherchat-vm:cc-first/server.csr "$site\server.csr"
Get-FileHash "$site\server.csr" -Algorithm SHA256
.\scripts\azure\issue.ps1 -Directory $site -Address $vm -Initialize
scp.exe -F $cfg "$site\ca.pem" "$site\server.pem" cipherchat-vm:cc-first/CipherChat-Linux-x64/
ssh.exe -F $cfg cipherchat-vm
~~~

回到虚拟机，先把下列两个地址替换为自己的值。初装核对私网接口、公网地址、证书链和密钥配对。脚本启用开机启动，第一次需显式启动。

~~~bash
cd ~/cc-first/CipherChat-Linux-x64
sudo bash install.sh '<VM_PRIVATE_IPV4>' '<PUBLIC_IPV4>'
sudo ss -lntp 'sport = :18443'
sudo systemctl start cipherchat
sudo systemctl status cipherchat --no-pager
~~~

确认启动前端口为空闲，启动后由 `chat_server` 独占。管理员在 Windows 端用 `.\scripts\azure\manage.ps1 Check` 再检查真实公网连接。C++ 客户端校验证书链、地址和 TLS 1.3。运维检查还将对端证书与本地保存的服务器证书逐字节比较。签发脚本中 `1.3.6.1.5.5.7.3.1` 是[证书服务器身份验证用途的标识符](https://www.rfc-editor.org/rfc/rfc5280.html#section-4.2.1.12)。

## 更新、备份与恢复

**先保护数据。** 系统盘可以跨重启保留数据。删除磁盘、磁盘损坏或误操作仍会导致丢失。本次没有创建付费备份或自动快照。升级前应通知使用者短暂停机，先检查磁盘空间。在维护窗口用管理员权限创建离线备份。仅向受保护的加密介质转存，备份中含敏感信息。服务器密钥和签名密钥需单独受控保管。

~~~bash
sudo bash -eu <<'BACKUP'
umask 077
out=$(mktemp -d /root/cipherchat-backup.XXXXXXXX)
systemctl stop cipherchat
trap 'systemctl start cipherchat' EXIT
tar -C /var/lib -czf "$out/state.tgz" cipherchat
tar -tzf "$out/state.tgz" >/dev/null
sha256sum "$out/state.tgz"
BACKUP
sudo systemctl is-active cipherchat
~~~

备份包括整个数据目录，避免只复制正在写入的 SQLite 主文件。需要恢复时，先停服务，另存现状，校验备份，在临时目录中解包，核对目录结构与两个数据库的 `PRAGMA quick_check`。在确认服务版本与表结构兼容后再替换整个数据目录，恢复属主、目录 0700 与数据库 0600，启动并检查日志。恢复旧副本会回退账号和投递状态，不能找回客户端已丢失的身份或历史。本次没有覆盖线上库做还原实验。

**再更新程序。** 用 `build.sh` 在本地重建，将新的安装包放在单独的目录。使用者应自行构建或通过独立渠道确认包的来源和清单，校验和只能发现文件变化。同版本更新可以重复执行。更新过程中不得重跑首次初始化或重建证书。

~~~powershell
$bundle = "$env:LOCALAPPDATA\CipherChat-Azure\CipherChat-Linux-x64"
.\scripts\azure\manage.ps1 Check -Bundle $bundle
.\scripts\azure\manage.ps1 Update -Bundle $bundle
.\scripts\azure\manage.ps1 Status
~~~

`Update` 通过 22 端口把两个程序文件、服务单元、安装脚本和校验清单复制到管理员专属的新目录，校验后运行 `sudo -n bash install.sh`。也可以在虚拟机上进入已验证的更新包目录，手动执行 `sudo bash install.sh`。脚本保留旧版本，以符号链接切换，启动后检查服务和本进程的监听端口。重启失败或监听检查失败会尝试切回旧程序及服务单元。该机制不回滚数据库，上传、服务配置重载或外部 TLS 探测失败时应结合日志排查。状态确认后按需清理旧安装目录，不要清理 `current`、正在使用的发布目录或数据目录。

## 证书续签

每次维护可执行 `openssl x509 -in /etc/cipherchat/server.pem -noout -dates`（需要读取权限）。服务器证书有效期 365 天，CA 有效期 3 年。没有自动续签。建议提前 30 天处理。根证书剩余寿命必须覆盖新服务器证书。签发电脑更换、DPAPI 密钥无法恢复或 CA 临近到期时，需要有计划地更换 CA 并重新发包。

1. 在已核验的虚拟机上用 `sudo openssl req -new -sha256 -key /etc/cipherchat/server.key -subj '/CN=CipherChat Server' -out /etc/cipherchat/server.csr` 生成新请求，按初装流程只取回公开请求并核对摘要。保存好旧的公开服务器证书，确认服务器私钥没有泄露。
2. 在原 Windows 账户执行 `.\scripts\azure\issue.ps1 -Directory $site -Address $vm`，不带 `-Initialize`。验证 CA 指纹未变。私钥泄露时不能复用原密钥。此项目没有在线吊销服务。
3. 通过核验过的管理通道上传新 `server.pem`。在上传目录按下面步骤验证并原子替换。先将 `vm` 设为真实公网地址。保留旧证书以便排错。

~~~bash
sudo bash -eu -s -- "$vm" <<'RENEW'
cfg=/etc/cipherchat
openssl verify -CAfile "$cfg/ca.pem" -purpose sslserver -verify_ip "$1" server.pem
test "$(openssl pkey -in "$cfg/server.key" -pubout)" = "$(openssl x509 -in server.pem -noout -pubkey)"
install -m 0640 -o root -g cipherchat "$cfg/server.pem" "$cfg/server.previous"
install -m 0640 -o root -g cipherchat server.pem "$cfg/server.next"
mv -T "$cfg/server.next" "$cfg/server.pem"
systemctl restart cipherchat
RENEW
~~~

4. 运行 `manage.ps1 Check`。同地址、同 CA 的正常续签无需重发客户端。地址变化时同步修改仓库外的配置和 SSH 记录、签发新地址证书、重新打包并通知获准用户。私网地址变化还要更新 `listen.env`、NSG 与 UFW 的目标。

## Windows 打包与测试

准备[Windows 构建依赖](BUILD_GUIDE.md)，使用已初始化的 Visual Studio x64 环境，或默认安装路径下的 Visual Studio 2026 Community。真实配置和包含预设的 CMake 缓存、程序、压缩包始终留在仓库外。若目标目录或 ZIP 已存在，先保留旧包并使用空的输出位置。下列命令在整合分支或独立候选工作树根目录执行。

~~~powershell
$site = "$env:LOCALAPPDATA\CipherChat-Azure"
$env:CIPHERCHAT_SITE = $site
$env:CIPHERCHAT_DEPS = '<包含 sdk、qr-sdk、libsodium-1.0.22 的绝对路径>'
$env:PROTOC = '<protoc.exe 的绝对路径>'
$info = Get-Content -Raw "$site\azure.local.json" | ConvertFrom-Json
[IO.File]::WriteAllText("$site\azure.txt", $info.Address)
.\scripts\azure\client.cmd pack
Get-FileHash "$site\CipherChat-Windows-x64.zip" -Algorithm SHA256
openssl x509 -in "$site\ca.pem" -noout -fingerprint -sha256
~~~

打包前会验证服务器证书、地址和根证书。仅嵌入公开根证书与地址，不含私钥。包中附带 Qt 插件、运行库、本机演示、操作说明和依赖许可。分发前参阅[第三方声明](../THIRD_PARTY_NOTICES.md)并核对授权和对应源码提供方式。只向已获准者私下交付客户端 ZIP，通过另一个可信渠道核对完整的 ZIP 摘要和 CA 指纹。不要对外传递整个管理目录或安装系统级根证书。

可选的 `accept.ps1` 使用独立资料和三个随机合成账号。`exchange` 每次都会新建三个云端账号，不要重复运行来掩盖错误。它测试私聊、好友、核验、群聊和附件，并留下一条待投递密文。记录输出的运行编号。维护窗口内重启服务或整机，确认服务已在线，先让收件人恢复，再检查附件和两次单独登录。

~~~powershell
.\scripts\azure\accept.ps1 -Phase exchange
$run = '<上一步的十二位运行编号>'
.\scripts\azure\accept.ps1 -Phase resume -Run $run
.\scripts\azure\accept.ps1 -Phase restored -Run $run
.\scripts\azure\accept.ps1 -Phase desktop -Run $run
.\scripts\azure\accept.ps1 -Phase desktop -Run $run
~~~

如需同时保留旧包，将 `CIPHERCHAT_SITE` 指向上述私有目录下全新的子目录，仅将 `azure.txt`、`ca.pem`、`server.pem` 放入子目录。仍用父目录保存管理配置。执行 `accept.ps1` 时加上 `-Candidate 子目录名`，脚本会先核对构建目录中的地址、根证书和当前服务器证书。

在同一批账号完成 `exchange` 和 `resume` 后，可运行 `./scripts/azure/accept.ps1 -Phase chat -Run $run`。程序打开两个 Windows 窗口，分别用回车和发送按钮发出合成消息，核对消息编号、正文、送达与已读图标，截图只存到私有检查目录。请勿在执行时切走焦点。新建的云端测试账号按桌面资料目录保存，老的单文件测试资料仍可使用。日常测试不需要重启服务器。

`resume` 只消费一次离线消息。测试口令只以当前用户 DPAPI 保护的临时文件保存，用于跨进程验证。完成所有阶段后可删除对应 `checks\<编号>\synthetic.dpapi`。不要删除真实用户的资料。该程序使用隔离进程或同进程的多个客户端对象，无法代表多地网络和人工核验。

## 成本

低负载课程测试可以沿用现有的突发型小规格主机和系统盘。定期检查 CPU 积分、可用内存、磁盘余量、出站流量和费用分析。大文件多次下载会增加外发流量。暂停演示期间若接受服务离线，可在 Azure 门户停止虚拟机并确认“已停止（已解除分配）”。只在 Linux 内关机仍可能产生计算费，解除分配后磁盘和保留的公网地址仍可能计费。恢复后先检查地址，再运行证书检查。[虚拟机状态与计费](https://learn.microsoft.com/en-us/azure/virtual-machines/states-billing) · [公网 IP 计费](https://azure.microsoft.com/en-us/pricing/details/ip-addresses/)
