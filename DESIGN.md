# CipherChat 桌面设计

## Windows 桌面体验 · 当前分支

[实机前后对照](docs/ui-redesign/index.html) · [颜色、尺寸、图标和动画](docs/ui-redesign/design-system.md) · [产品流程](docs/ui-redesign/product-audit.md) · [调研](docs/ui-redesign/research.md) · [引用与许可](docs/ui-redesign/references.md) · [分轮验收](docs/ui-redesign/iterations.md)

- 正式标志 B 和深绿色窄栏标明当前页面。窗口小于 960 个逻辑像素时压缩栏宽。头像、名称和最后一句优先，草稿从原回执旁分离。群头像优先自定义图片，默认组合最多四个成员的缩略图。
- 普通聊天不需要跟踪连接和解密过程。消息气泡提供时间和图标，右键自己发出的消息才打开详情。区分送达、已读和保存到本机。无法确认具体时间时直接说明。
- 资料页放核验入口，设置按常规、隐私与安全、设备与连接、安全中心分组。技术字段需要主动展开。有实际风险时保留警告和必要的明确确认。
- [Panel](src/network/panel.cpp) 提供联系人、消息与真实状态。显示逻辑由 [Chat](src/network/Chat.qml)、[Bubble](src/network/Bubble.qml) 和 [MessageStatus](src/network/MessageStatus.qml) 负责。图片、图库和动画均在本地处理。

以下是各阶段当时的设计。旧版的固定参数、网络演示和群头像方案仅用于历史核对。

## 参考与取舍

Kaidan 的横屏展示将联系人和当前聊天并排，窄屏仍保留进入会话的入口。CipherChat 在 850 个逻辑像素以下缩窄名单，保留联系人与正文的对应关系。[Kaidan 官方界面](https://apps.kde.org/kaidan/)

Nheko 的 TimelineView 将顶栏、消息区、空会话和输入焦点分别管理。CipherChat 将联系人模型和消息模型放在 C++ 中，Qt Quick 只安排显示和键盘交互。[Nheko 的 QML 源码](https://raw.githubusercontent.com/Nheko-Reborn/nheko/master/resources/qml/TimelineView.qml)

Telegram Desktop 的源码单列历史视图。Signal Desktop 提供完整桌面客户端源码。这两个项目用作会话与消息分工的对照。WhatsApp Desktop 用作桌面交互参考，未审阅其内部实现。[Telegram 历史视图](https://github.com/telegramdesktop/tdesktop/tree/dev/Telegram/SourceFiles/history/view) · [Signal Desktop](https://github.com/signalapp/Signal-Desktop)

## 视觉规范

| 元素 | 规范 |
|---|---|
| 颜色 | 导航深松绿 #163c34，浅色画布 #eff4f1，深色画布 #132222。选中联系人和发出消息使用同组低饱和绿色。 |
| 字体 | 优先 Microsoft YaHei UI。正文 14、辅助文字 12、标题 23 个逻辑像素。用户正文按纯文本排版。 |
| 间距 | 导航宽 76，名单宽 244，紧凑布局宽 174。列表外边距 16，标题左边距 24。 |
| 圆角与标识 | 输入框 8、按钮 9、气泡 14。导航用中文文字，头像取昵称首字符，未读数量单独显示。 |
| 布局 | 登录提供地址、端口、证书和昵称。会话依次为导航、联系人、聊天区。服务器页可调整连接参数、断开和重连。设置页切换主题。 |
| 状态 | 本机接收时写入时间。服务器确认转发后更新发送状态。连接失败返回登录页，重复昵称可直接改名。 |

## 核心实现

- [Desktop 与 Rows](src/network/desktop.cpp) 通过 Qt 的信号与槽（signals and slots）接收网络事件。Rows 继承 QAbstractListModel，把一组行提供给界面。每次登录清空上个身份的会话。
- [ChatClient](src/network/client.cpp) 负责 TLS 证书校验、登录和服务器确认。客户端内存保留本次登录的正文；主题和连接参数用 Qt Settings 保存。
- [Chat.qml](src/network/Chat.qml) 负责登录、会话、设置、服务器四个视图，以及输入框和消息气泡。[Theme.qml](src/network/Theme.qml) 统一两套颜色。

## 本机运行与人工验收

在项目根目录打开 PowerShell，生成一次性测试证书。每次生成选择一个尚未存在的目录。

```powershell
$env:Path="$PWD/build/sdk/bin;$env:Path"
python scripts/certs.py build/gui-manual-ca
./build/gui-release/chat_server.exe build/gui-manual-ca/server.pem build/gui-manual-ca/server.key 9443
```

在第二个 PowerShell 也设置上述 Path。运行下面的命令后，Alice、Bob、Carol 会各有一个窗口。

```powershell
foreach ($name in 'Alice','Bob','Carol') {
    Start-Process ./build/gui-release/chat_client.exe -ArgumentList "localhost 9443 build/gui-manual-ca/ca.pem $name"
}
```

1. Alice 选择 Bob，输入中文，Shift+Enter 换行，Enter 发送。核对 Bob 收到的发件人、时间和正文，Carol 的会话应为空。
2. 在设置里切换深色，把窗口缩窄，检查换行、输入焦点和未读角标。
3. 退出 Bob，再由 Alice 给 Bob 发一条，检查发送失败。关闭服务器检查断线提示。
4. 单独打开 cipherchat.exe，手填地址 localhost、端口 9443、测试 CA 的路径和昵称。依次尝试重复昵称、错误 CA 和正常登录。
5. 用常用的 Windows 中文输入法选词并回车确认，核对候选词确认与发送的顺序。此项保留给人工验收。

## v0.6.0 群聊界面

沿用现有颜色、间距与会话布局。会话列表可切换私聊和群聊。群主可多选好友发出邀请，受邀者在独立卡片中接受或拒绝。群成员与安全面板显示角色、已签名的版本和设备核验状态。逐成员详情读取发送时保存的目标，区分服务器保存、设备解密、已读和失效原因。

真实 Windows Qt 窗口做了两轮以上视觉调整。第一轮将容易忽略的邀请改为居中卡片，并移除过时的好友操作反馈。第二轮在窄窗和深色主题检查换行、头像及未读数，给长群名预留标题空间、精简气泡状态。最后检查逐成员投递对话框并改善背景对比度。截图来自使用三个合成账号的桌面测试。[截图与验收步骤](docs/v0.6.0-acceptance.md)
# v0.6.1 附件界面设计

在消息输入区提供附件选择和拖放入口。附件卡片显示名称、大小以及发送或接收操作。进度用于反映密文传输。附件描述送达、文件认证成功和用户已读各用独立状态。已认证文件由用户选择另存为，主动打开动作由用户触发。仅在另存成功后显示受限的本地 PNG/JPEG 预览，气泡为图片和操作留出宽度。发送端的送达详情只反映附件描述。[合成数据窗口截图](docs/evidence/v061/group-attachment.png)

## v0.6.1 桌面修订

负责人选定 [B 气泡 C](docs/brand/B.svg)。透明圆角底 #106048，线条 #cdffe3。Windows 资源包含 16、24、32、48、64、128、256 七档，应用标识 CipherChat.Desktop。自定义群头像优先，否则按成员账号排序取前九位。

Theme 中 canvas/panel/ink/muted/accent/wash/line 分别控制背景、面板、正文、辅助信息、强调、选中及边线。微软雅黑 UI 正文 14，标题 21，辅助 12。间距以 4、8、12、16 为主，控件圆角 10，气泡 14。正文优先，弹窗以遮罩分层。Motion 按压 90、悬停 120、进入 170、弹窗 190、背景 210 毫秒。启动读取 Windows 客户区动画偏好，设置页可减少动画。颜色切换时文字和控件背景同步更新。

## v0.7.0

设置页分通信与设备、联系人、本地隐私三块。未知值显示为待确认或横线，不展示安全分数。身份弹窗保留 60 位手动号码，导入前需确认独立渠道。锁屏使用独立窗口，保留品牌和明暗主题，隐藏账号、昵称、附件与会话。Ctrl+L 手动锁定。提示默认仅新消息，关闭或切换页面清除旧横幅。

## Windows 方案 B · 桌面重构

[实际窗口与复验步骤](docs/ui-review/windows.md)。优先展示聊天内容。标题和头像打开可关闭的资料栏，行级动作放在右键与更多菜单。安全阻断和发送异常保持可见。Qt Quick Controls 负责菜单和焦点，图标采用 Lucide 路径，许可随包保留。
