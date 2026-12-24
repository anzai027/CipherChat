# Windows 桌面视觉迭代

在本机用同一套合成资料、窗口客户区、8 条固定正文及 2 个可选附件重拍。场景来自 tests/visual.cpp。群聊使用 1280×720，紧凑版使用 800×600，日期按运行日显示。相邻轮次使用前一版的完成图作为修改前截图。截图选择和原尺寸查看见本目录的 index.html。流水记录中的文件名相对 src/network，其他目录另标。

评分顺序为布局 15、气泡 15、头像列表 10、背景 10、控件 10、动效 10、明暗主题 10、一致性 5、适配 5、可访问性与性能 10。尚未测过的部分保守计分。数字仅为同一评审者比较优先级的记录。

## 01 · 分开导航与阅读区域

[改前](screenshots/baseline/group.webp) · [改后](screenshots/round-01/group.webp) · [紧凑窗口](screenshots/round-01/compact.webp) · [引用](screenshots/round-01/reply.webp)

- 原来名单和导航共用渐变。右侧画布外面还有一圈色带，窗口变矮时最后的文件会被挡住。
- 改了 Chat.qml、Theme.qml、Tool.qml、Glyph.qml 和 tests/visual.cpp。深绿窄栏保留正式图标，服务器与设置下移。名单改成自适应宽度，顶部基线对齐，搜索框获得焦点有提示。底部跟随状态下随宽高重新定位。
- 逐图对比，缩窗后能看到最后一句，引用时能看到 PDF 的完整时间和勾。首轮启动因动画写入只读颜色失败，保留 round-01/run.txt。修正后 round-01b 固定场景通过，startup、desktop、panel 3/3，30.98 秒。
- 仍有同色方头像、空旷底色、时间另起一行和偏密的群昵称。下一步重点是头像、会话列表和壁纸。
- 自评 13/8/5/6/7/4/7/3/3/5，合计 61。布局和底部位置有实图和断言。动态、全倍率和性能尚未验收。

## 02 · 会话、头像与三套壁纸

[改前](screenshots/round-01/group.webp) · [改后](screenshots/round-02/group.webp) · [夜间](screenshots/round-02/night.webp) · [自定义照片](screenshots/round-02/portrait.webp) · [紧凑](screenshots/round-02/compact.webp) · [等高线](screenshots/round-02/paper2.webp) · [星图](screenshots/round-02/paper3.webp) · [纯色](screenshots/round-02/paper0.webp) · [夜间等高线](screenshots/round-02/dark2.webp) · [夜间星图](screenshots/round-02/dark3.webp) · [夜间纯色](screenshots/round-02/dark0.webp)

- 名单里同样的方块很难凭颜色区分人。群头像只有两个字，末条消息的状态缺失。原来单色聊天区在长宽比大的窗口尤其空。
- 修改 Avatar、GroupAvatar、Theme、Tool、Glyph、Chat、panel、history、CMakeLists.txt、tests/visual.cpp、tests/history.cpp，新增 art.h、art.cpp、wallpaper.cpp。按账号选色，按文字边界取简称。使用本机受保护的小图和圆形裁切，群头像按 1 至 4 个位置组合。名单固定时间、角标和状态列，显示数据库已有的末条发送状态。
- 分别看了日夜两版随笔、等高线、星图和纯色。随笔有聊天、信封和锁，远看轮廓轻，选为默认。等高线的波峰有明显重复，星图更稀，保留为可选。放大实图发现四人头像里挤了八个字，第二次改成每人一个字，浅色深底主按钮和未读数恢复白字。
- round-02 和 round-02b 均跑通固定场景。后者含头像隔离、重开、取字和 8 个壁纸实景，4 项通过（含初始化与收尾）。startup、desktop、panel 3/3，30.52 秒。history 1/1，2.07 秒。另看了 150% 硬件渲染。照片仅本机显示，未改协议。
- 自评 13/8/9/9/8/5/8/4/3/6，合计 73。短消息仍有一整行只放时间，群昵称、头像和正文挤在一起，引用挤掉上方消息。下一轮调整会话内排版。

## 03 · 气泡、连续消息、附件与输入

[改前](screenshots/round-02/group.webp) · [改后](screenshots/round-03/group.webp) · [附件与引用](screenshots/round-03/reply.webp) · [未读](screenshots/round-03/unread.webp) · [发送状态](screenshots/round-03/states.webp)

- 旧版 720 高的群聊会截去第一条。新的 Bubble.qml 用字宽计算时间所需区域，最宽 576，短句与时间同排。发送者、日期、未读边界和 3 分钟间隔决定分组，群昵称在开头，头像在末尾。引用最多两行，输入栏的引用最多一行，编辑区最高 132。
- 还修改了 Chat.qml、MessageStatus.qml、Glyph.qml、desktop、panel、history、两处 CMakeLists.txt 和 tests/visual.cpp。回执只更新对应行，历史加载与实时插入分开。文件注明认证结果，只有认证过的本机缩略图可以点开。保留失败、未知、过期和失效解释。
- round-03a 的标签属性错误阻止加载。03b 已能完整显示八条，发现宽度循环依赖和两个图标断笔。03c 修复后又在未读截图看见悬浮箭头盖住勾，03d 移到标题栏。新增重叠、跨日、同名、长链接、Shift+Enter、输入高度、回执更新和回到最新检查。
- round-03d 固定场景与布局 4 项通过（含初始化与收尾），未见 QML 警告。startup、desktop、panel 3/3，30.64 秒。history 1/1，2.07 秒。每次失败和警告都留在本机原轮次目录。
- 自评 13/14/9/9/8/6/8/4/4/7，合计 82。明暗模式正文与时间均可读。个人资料面板仍有多排操作，原始菜单缺少层级，进入动画需要连续帧验证。

## 04 · 菜单、资料面板、确认与动效

[原群资料](screenshots/round-03/group-drawer.webp) · [新群资料](screenshots/round-04/group-drawer.webp) · [原菜单](screenshots/round-03/list-menu.webp) · [新菜单](screenshots/round-04/list-menu.webp) · [多文件](screenshots/round-04/confirm.webp)

- 原先每个成员旁都有管理框，底部又排着两行按钮，确认键还混用英文。现在使用中文标题和统一操作区，把成员操作按本人、角色和权限收进菜单。删除、转让会说明目标。消息和会话菜单预留窗口边距。右键可直接标记已读、清空指定会话本机记录，未增加单条删除或删除账号关系以外的操作。
- 修改 Chat、Glyph、Bubble、MessageStatus、panel、tests/panel.cpp、tests/visual.cpp，新增 scripts/film.ps1。右键按键、面板滑动、点击外部、信息目标和文件确认都有实际事件。资料面板只在当前身份下可操作，切换会话关闭相关弹窗。
- 03nav 原菜单只存到一帧。04a 的菜单退出后 Esc 不能关群资料。修复点击穿透和焦点后 04b 跑通。04c 看到盾牌内部的勾偏移，送达状态只存到一帧，调整图标坐标和第二笔的独立动画，进度测试先等到初值再改变。04d 逐帧放大见单勾、第二勾出现和已读变蓝，侧栏打开和收回均有中间位置。
- 04d 硬件渲染 6 项通过（含初始化与收尾）。startup、desktop、panel 3/3，32.16 秒。三名本机合成账号测试验证操作乙的消息时仍留在甲。程序实帧拼成 1024×680 的 11.5 秒静音视频。编码 30 帧/秒不代表实测吞吐量。
- 自评 14/14/9/9/9/9/8/4/4/7，合计 87。当前主要差距是联系人、登录与设置页中的留白和默认控件，尚未跑完缩放组合。

## 05 · 首屏、联系人、设置和其他页面

[原登录](screenshots/round-04/login.webp) · [新登录](screenshots/round-05/login.webp) · [联系人](screenshots/round-05/contacts.webp) · [原设置](screenshots/round-04/settings.webp) · [新设置](screenshots/round-05/settings.webp) · [夜间](screenshots/round-05/settings-dark.webp)

- 登录和锁屏之前只有一小块居中表单。现在左边为原创山景、正式标志及名称，右边为限宽的表单。联系人从一排管理按钮变成名单和好友申请两栏。设置先给外观、背景预览和通知，安全检查单独进入。
- 修改 Chat、Lock、Tool、Glyph、Theme、panel、CMakeLists.txt、tests/panel.cpp、tests/visual.cpp。新增 Landscape、Press、Entry、Selector、Toggle、Preferences。搜索成功但无线索时给空态，失败不会显示成空结果。
- 05a 看过首批表单后增加背景预览。05b 查看 800×600 的菜单，发现资料操作跑到左下角。05c 改为跟随按钮并检查相对位置。录像里菜单触发后浮出旧提示，05d 抑制已点击提示。05e 修正主题过渡中间帧的灰底，随后让按钮同时换色。05f 失焦后 Esc 没关掉连接框，后续动作被遮挡。05g 日志确认失焦，也发现新增的焦点检查误以为下拉框浮层自己收按键。05h 检查实际键盘接收者，保留 Esc 必须关闭的断言。
- 05h 运行固定场景和页面集，4 项通过（含初始化和收尾）。查看 800×600 的菜单、主题切换、通知和锁定时间连续帧，录像 5.83 秒。startup、desktop、panel 3/3，32.42 秒。05live 另跑带有原生对话框检查的合成账号测试，1/1，33.97 秒。
- 自评 14/14/9/9/9/9/9/4/4/7，合计 88。画面仍有技术字段和重复状态文案。按[体验审查](product-audit.md)继续处理消息详情、安全信息分层和日常流程，将总体验收顺延到改完之后。

## 06 · 只在需要时查看消息详情

[原状态](screenshots/round-05/states.webp) · [新状态](screenshots/round-06/states.webp) · [原群详情](screenshots/round-05/group-deliveries.webp) · [真实群回执](screenshots/round-06/group-deliveries.webp) · [私聊](screenshots/round-06/private-info.webp) · [多种成员状态](screenshots/round-06/group-info.webp)

- 同一组七个气泡在 800×600 中，原来末条大约到 y=520，新版到 y=363。去掉常驻技术解释。会话标题只给姓名和在线状态，列表与气泡共用八种标记。状态图不可点击，悬停和辅助阅读给短解释。只从发出的消息菜单打开轻量详情。群成员按这条消息的收件人分组。附件单独说明无法确认下载。
- 修改 Chat、Bubble、Glyph、MessageStatus、desktop.cpp、panel、tests/panel.cpp、tests/visual.cpp。恢复待发项时区分占位数据和用户正文，只有读到原时间才显示。保留原始状态测试及重试。增加进度变化、未知时间、非本人消息、切换会话清除详情和菜单实际点击。
- 06b 在矮窗口只露出最后一个人的半个头像。06c 收紧高度但在连跑中悬停失败。06d 截到被系统遮挡后视图仍为旧宽度的画面，不能作为合格图。06e 加强窗口曝光、内容尺寸和坐标检查。06e 录像里第二次打开弹层有一帧全亮。按 [Qt 弹层过渡说明](https://doc.qt.io/qt-6/qml-qtquick-controls-popup.html#popup-transitions)改成直接动画控制透明度，06f 和 06g 录到重新从零渐入。原始失败日志保留。
- 06g 通过 5 项（含初始化与收尾），查看 4.27 秒实帧。startup、desktop、panel 3/3，35.47 秒。实连三端右键打开群详情并验证两位收件人。五人四分类和状态组合是合成场景。
- 自评 14/15/9/9/9/9/9/4/4/7，合计 89。回执简化后，登录、群管理和错误提示里仍有术语，下一轮继续重排信息。

## 07 · 先解决问题，再解释原因

[原身份提醒](screenshots/round-05/identity.webp) · [新提醒](screenshots/round-07/identity.webp) · [首次使用](screenshots/round-07/first-use.webp) · [原重连](screenshots/round-07/reconnect-before.webp) · [重连](screenshots/round-07/reconnect.webp) · [真实核验](screenshots/round-07/number-dark.webp)

- 原界面先收密码再要求配置连接，断线时又显示密码框。现按实际配置区分首次使用、登录和后台重连。普通成功没有弹窗。保存文件给短提示。首次联系与换设备采用不同色带，换机仍有二次确认。核验面板改为头像、昵称、三行分组数字和二维码。
- 修改 Chat、panel、messenger、CMakeLists、tests/panel.cpp、tests/visual.cpp，新增 notice.h/cpp。保留原连接验证和重试边界。风险单独排队，同类消息合并，普通事件无法顶掉警告。错误文本由本地映射，避免直接显示服务端字段。
- 07a 文字属性不兼容，07b 核验面板里变量名冲突导致二维码未加载。修正后 07c 已通过双端二维码、证书与重连相关检查，仍能看到重连时多余的表单。07d 改为可取消的进度提示，录到持续转动，静态截图相同帧检查失败。07e 先断言在转，再启用减少动画并断言停稳。对比录像和 800×600 的号码、提醒、换机和重连图。
- 07e 图形场景 5 项通过，视频 7.20 秒。startup、desktop、panel 3/3，51.95 秒。错误和过期证书均确认拒绝。消息与文件异常横幅通过模拟相应事件触发，不能当成网络篡改试验。
- 自评 14/15/9/9/9/9/9/4/4/8，合计 90。安全中心仍直接显示设备编号等字段，设备页的退出按钮横跨整个表单。下一步拆分日常设置与诊断信息。

## 08 · 把技术诊断收进高级页

[原安全中心](screenshots/round-07/security.webp) · [新安全中心](screenshots/round-08/security.webp) · [高级页](screenshots/round-08/security-advanced.webp) · [隐私](screenshots/round-08/privacy.webp) · [原设备页](screenshots/round-07/server.webp) · [设备与连接](screenshots/round-08/server.webp)

- 原设置把外观、应用锁和通知挤在同一页，设备连接复用登录表单，安全中心一打开就显示内部编号。改为常规、隐私与安全、设备与连接、安全中心。日常核验结果列姓名，技术信息再点一次，查看编号还须主动展开，离开后收起。只管理本机登录，没有伪造其他设备列表。
- 修改 Chat、Glyph、Preferences、guard、panel、tests/panel.cpp 和 tests/visual.cpp。改密、资料和应用锁统一右侧保存，密码输入随关闭清空。资料按现有服务器上限校验。只换自动锁定时间时，验证现有口令后沿用它。关闭保护需要原口令与单独确认。
- 08a 检查已连接的双主题和未连接的合成安全页，修正资料表单无标签、空白提示占位、壁纸预览过扁与未核验为空时重复展示。08b 检查 800×600 的资料、按钮、锁定间隔、隐私和进入高级页的连续帧。试了错误口令保留 5 分钟、正确口令改为 15 分钟、关闭前保持启用以及超长中文简介禁止提交。
- 08a 和 08b 各有 4 项图形场景通过。startup、desktop、panel 两次各 3/3，38.47 秒与 37.03 秒。08b 实帧视频 6.23 秒。
- 自评 14/15/9/9/9/9/9/5/4/8，合计 91。尚需从零实测新手点击步骤。好友查找、从不同入口切换会话、建群时的身份条件仍值得复查。

## 09 · 从第一次打开，到两人真正聊起来

[发出申请前版](screenshots/round-09/sent-before.webp) · [新版](screenshots/round-09/sent.webp) · [已成为好友](screenshots/round-09/friends.webp) · [联系人资料](screenshots/round-09/details.webp) · [切回草稿](screenshots/round-09/draft.webp) · [切换首帧原状](screenshots/round-09/before-dark.webp) · [首帧修复后](screenshots/round-09/after-dark.webp)

- 两个本机客户端真实注册、登录、加好友、核验、聊天、传图和文件、建群、查资料、改设置。发现已发申请在两处显示，已是好友还能再发申请，看资料得先打开会话，编辑中的消息还能跟到另一个人。现按关系合并结果，联系人悬停可直接看资料。会话草稿按对象分开，最多 64 份，锁定或离线清除。应用内仅暂存文字，不自动恢复待发附件。
- 改动 Chat、Entry、Press、Toggle、panel、CMakeLists 和新增 tests/journey.cpp。模拟输入法选词回车时原来插入空行，已拦截组合中的回车，并断言双方实际收到的两行文本。连接设置和注册各从 5 次点击减至 4 次，申请从 3 减至 2，直接查看资料从 3 减至 2，选附件需要核验时从两层面板减至一层。
- walk-01 暴露选词问题，02 在保存框打开后改路径过晚，合成图落到系统下载目录。核对文件时间、长度、摘要后已移回本次测试目录。改为构造测试客户端时注入临时下载目录，默认客户端仍用系统目录。03 完成改版前走查。04 修正控件同名，05 改为等待异步历史加载并逐字核对。06 的启动、桌面、端到端流程与面板 4/4，52.95 秒。07 单独复查通过，19.35 秒。
- 09a 连续帧里发现切换时联系人白底白字。改为只过渡悬停、按下和焦点的强度，主题底色与字色同步切换。09b 对比第一帧和后续帧，7.80 秒实录，图形场景 5 项通过。startup、desktop、panel 3/3，39.27 秒。
- 自评 14/15/9/9/9/9/10/5/4/8，合计 92。建群的朋友选择区很空，已核验者仍看到核验要求。创建后没有进入新群，成员列表里我的昵称、头像与个人资料不同。下一轮修复群聊流程。

## 10 · 让群主和受邀人都知道下一步

[原建群](screenshots/round-09/create.webp) · [新建群](screenshots/round-10/create.webp) · [搜索](screenshots/round-10/group-filter.webp) · [原落点](screenshots/round-09/created.webp) · [新落点](screenshots/round-10/created.webp) · [原邀请](screenshots/round-09/invitation.webp) · [新邀请](screenshots/round-10/invitation.webp) · [原成员](screenshots/round-09/members.webp) · [新成员](screenshots/round-10/members.webp) · [撤回邀请](screenshots/round-10/pending.webp)

- 从一个好友和九个好友的两组图中，看到空白、末行被截、所有人都显示核验说明、没有搜索入口。改为整数行高、按人数收放，已核验的可以勾选，需要核验的单独指路。过滤现有成员及已邀请者。建群从 4 次点击减为 3 次。当前设备的核验结果只用来帮助选择，提交时依然执行原检查。
- 修改 Chat、GroupAvatar、art、messenger、panel、tests/journey.cpp、tests/visual.cpp、scripts/film.ps1。协议只说明当前邀请、成员和上次群操作，没有拿上次操作者充当邀请人。群主收到确认、完成同步和成员核查后，仍在原页面才进入新群。已有输入、换会话或锁定均取消自动进入。只有一个人时取群名，之后用组合头像。纠正了成员的登录名、所有“某同学”都用“同学”当缩写的问题。
- 10a/b/c 各 5 项图形测试通过，三次 startup、desktop、panel 各 3/3，分别 38.94、39.81、39.40 秒。10c 实录 7.00 秒。逐帧检查了建群面板进场和选中圆勾，检查了不同成员数、身份与长中文名称。
- walk-08 在创建者跳转断言失败。09 记录到确认到来时窗口仍在关闭动画中，按新操作取消跳转，取消原先的可见性条件后通过，21.16 秒。检查发现撤回邀请只有一个菜单项。10 把它简化成一行入口，仍确认后才发送操作，实际按 Esc 验证邀请没有消失。复查通过，20.65 秒。
- 自评 14/15/10/9/9/9/10/5/4/8，合计 93。群头像、身份分流、本人信息与邀请流程已双端核对。文件大小还显示英文 bytes，大图打开后偏糊，长历史滚动和收发时的位置保持还需实测。

## 11 · 图片预览、长历史与筛选

[原预览](screenshots/round-10/preview.webp) · [新预览](screenshots/round-11/preview.webp) · [放大](screenshots/round-11/zoom.webp) · [原文件](screenshots/round-10/files.webp) · [新文件](screenshots/round-11/files.webp) · [原滚动](screenshots/round-10/scroll.webp) · [新滚动](screenshots/round-11/scroll.webp)

- 原预览总把受限缩略图放大两倍多，保存提示露出半截。默认改为按预览尺寸显示，可双击、按键或点击图标放大。文件气泡根据文件名和大小收窄。原先 16 bytes 现在显示为 16 字节。保留预览输入、输出和认证限制。11a 实帧看到缩小时图片比外框先跳到目标，11b 统一用一个动画值，复看了首帧、中间帧和结束帧。
- 修改 Bubble、Chat、Theme、desktop.cpp、panel、tests/visual.cpp、tests/journey.cpp。会话筛选不再重排消息，用户名也能搜索。会话行回收关闭菜单。当前消息列表按未变的前段复用排版，更新位置前一条同时重算。用 512 条历史与 83 个会话验证，见[性能记录](performance.md)。
- 图形测试 11a 有 6 项、11b 有 8 项通过，视频 12.43 秒。两次 startup、desktop、panel 各 3/3，38.43 和 39.81 秒。walk-11 的双端操作通过，20.84 秒。普通预览看不到遮挡，关闭后图片数据清空。专门的后台隐藏窗口没有可关闭的句柄，已另用可见窗口核实内存。
- 自评 14/15/10/9/9/9/10/5/4/9，合计 94。三次独立复测的刷新和筛选结果均改善，滚动最长间隔仍有一次 36 毫秒。下一步检查切回刚离开的群时是否短暂清空，以及连续发送时阅读位置会不会丢失。

## 12 · 连续切换和连发时的第一帧

[原切换](screenshots/round-12/switch-before.webp) · [改后](screenshots/round-12/switch.webp) · [原连发](screenshots/round-12/burst-before.webp) · [改后](screenshots/round-12/burst.webp) · [另一端](screenshots/round-12/arrival.webp)

- walk-12pre 在同一私聊、群聊间真点击 24 次，11 次切回群聊时只有壁纸。12 条短消息按序到达，但软件渲染把文件图标、勾和时钟留到了标题和输入区。逐像素核对两块区域，新增顺序、去重、草稿隔离、切换首帧非空以及所属会话检查。
- 改动 Chat、Glyph、panel 和 tests/journey.cpp。切回最近一个群时复用现有消息，内容改变后失效。换会话、锁定、清除和离线后，旧查询不能覆盖新界面。软件渲染把矢量图标限制在小图层内。12a 仍看到两个选中标记，12b 先切换标记再过渡底色。
- walk-12a/b 各用两个本机客户端，切换 24 次，空白均为 0。发出 12 条到全部收到并确认用时 943、1062 毫秒，按原文、顺序和标识逐条核对。测试账号每次重建，昵称与消息相同，头像配色、设备时间随实际账号和时钟变化。12b 图形测试 6 项通过，录制 12.50 秒，复核切换、收到和发出三段帧。startup、desktop、panel 3/3，40.04 秒，单独 journey 1/1，24.24 秒。
- 自评 14/15/10/9/9/10/10/5/4/9，合计 95。画面状态已能跟上快速操作，但翻到旧消息时收到群回执仍可能重置阅读位置。下一轮处理持续阅读和历史分页，不以分数结束验收。

## 13 · 翻页后保持原阅读位置

[上翻前](screenshots/round-13/page.webp) · [原来跳到 12:00](screenshots/round-13/earlier-before.webp) · [改后仍是 12:30](screenshots/round-13/earlier.webp) · [原回执](screenshots/round-13/progress-before.webp) · [新回执](screenshots/round-13/progress.webp) · [来新消息](screenshots/round-13/reading.webp) · [按钮被截断](screenshots/round-13/past-before.webp) · [已修正](screenshots/round-13/past.webp) · [回到最新](screenshots/round-13/now.webp)

- 13pre 发现翻页后阅读的气泡消失，收到回执时列表从 120 条退回 60 条。13a 找回气泡但偏移 46 像素，失败后场景残留影响了另外两项。13b 同步定位太早，找不到目标。13c 等列表更新后按气泡和作者定位，静态位置正确，但首帧仍偏移，旧消息末尾的按钮被截断。13d 调整按钮，实测首帧仍只有 28。13e/f 跟踪该气泡布局变化，翻页前、首帧、稳定后、回执后均为 74，第一帧就对齐了。翻阅时不播放新消息动画，回到最新只需一次点击。
- 修改 Chat、panel、messenger、history、tests/visual.cpp、tests/groups.cpp、tests/journey.cpp。翻页时只保留当前聊天的阅读区，群最多 180 条、私聊 512 条。与最新记录分开，避免旧页挤掉最新内容。滚动到不相接的区段时明确显示返回入口。还验证了重复页面去重、300 条私聊、旧消息引用和详情、旧私聊的已读。旧群消息按群、本人和消息标识读取已有状态，不能读取他人或已清除的消息。查询仍按原方式解密，不改库结构或网络格式。
- 13f 图形测试 7 项通过。startup、desktop、panel 3/3，39.34 秒。history、groups_state、group_delay 3/3，41.63 秒。翻页用合成数据模拟分页结果，数据库筛选、真实群投递另外验证。
- 关闭证据采集后 dry-13 的另存为未打开。原测试在菜单刚可见时就点了保存，增加等待菜单已展开、核对弹窗所属消息的断言。dry-13b 以系统缩放不截图通过 journey 1/1，用时 18.51 秒。未扩大超时。
- 自评 14/15/10/9/9/10/10/5/4/9，合计 95。上翻时的跳动和截断已消除，下一步检查所有窗口和缩放组合、图标清晰度及较小文字的明暗对比。

## 14 · 大屏留白、标志、文字对比和图标缺笔

[大屏改前](screenshots/round-14/wide-before.webp) · [改后](screenshots/round-14/wide.webp) · [150% 被裁切](screenshots/round-14/cut.webp) · [修复](screenshots/round-14/icons.webp) · [错误朝向](screenshots/round-14/reversed.webp) · [200% 原状](screenshots/round-14/empty.webp) · [200% 修复](screenshots/round-14/full.webp)

- 短聊天在 1920×1080 把最新消息留在距输入框四百多像素的位置。改成贴近输入区排列，输入时目光不用上下找。正式标志按原矢量路径绘制。标题和菜单改用“聊天”，保存文件保留脱离加密保护的提示。夜间时间和引用颜色偏灰，改后在发送气泡上的对比分别为 4.73、4.79，浅色为 4.95、5.22。常用色组合最低为 4.61。测量的是颜色值，不能代替人眼检查。
- 修改 Avatar、Brand、Bubble、Chat、Glyph、Landscape、Lock、Theme、CMakeLists、tests/panel.cpp、tests/visual.cpp、scripts/visual.ps1、scripts/visual-matrix.ps1。14b 编译受 Windows 宏影响，换成 Qt 版本的最值函数。原先大窗口被系统缩小，测试专门锁定超屏窗口尺寸并核对像素，生产窗口限制没有放宽。
- 不写图片时 dry-14a 有 5 项过早点击或检查。改为检查渲染稳定和控件是否就绪。14b 的第三页曾在恢复位置时抢走后续滚动，增加用户开始滚动或复用时取消定位，检查滚动前后为同一条消息，第二次翻页也保持 74 像素。dry-14c 的 startup、desktop、visual、journey、panel 5/5，85.83 秒，包含原生另存为窗口检查。
- 另查放大图发现软件渲染时 150% 只剩半个图标，200% 不显示。旧实现的像素断言实测只画出 32×16。直接裁切解决缺笔却重现快速连发后标题残影，walk-14a 失败。glyph-14b 移动图层无效。14c 改为从原点绘图但纸飞机和勾上下颠倒。14d 在图层内校正方向，加入尖端方向和像素覆盖检查。软件五档各 3 项通过。dry-14d 的 visual 13 项通过，32.63 秒。walk-14d 的 24 次切换没有空白，12 条消息送达用时 600 毫秒，连发前后标题与发送按钮逐像素一致，含启动、桌面和面板共 4/4，54.57 秒。
- 图形硬件下 round-14a 录制 12.07 秒，逐帧复核收发。dpi14 的 5 种尺寸 × 5 档比例 × 明暗 × 群和私聊，再加 800×600 的菜单与资料，共 120 张，全部核对尺寸和布局，按比例抽看对照图。超屏测试能验证窗口内容，不能证明在实体多屏间拖动无误。
- 自评 15/15/9/8/10/10/10/5/5/8，合计 95。软件渲染下小头像的边缘仍稍硬。宽屏留白移到上方后，壁纸中相同图形的重复变得明显。下一步处理这两项并测量壁纸首次生成成本。

## 15 · 大屏壁纸和小头像边缘

[原版](screenshots/round-15/old.webp) · [新版](screenshots/round-15/wide.webp) · [原头像](screenshots/round-15/avatar-before.webp) · [新头像](screenshots/round-15/avatar.webp) · [小图改前](screenshots/round-15/settings-before.webp) · [小图改后](screenshots/round-15/settings.webp)

- 原壁纸在宽窗口上可以沿着同一条线找出重复的图形。将基本单元扩为四种交错的笔画、位置和角度，保持相邻边缘连续。实图中相邻图形的重复减少。直接扩大图片生成需要 91.08 毫秒，换成后台直接提供图片后降至 10.97 毫秒。对比的是素材首次绘制。详见[性能记录](performance.md)。
- 三倍放大同样的头像，发现软件后端小圆边缘有阶梯。仅此后端改为纯色，其余沿用微渐变，复查群头像和个人头像。15b 的设置小图看不清，15c 放大后，录屏第一帧出现空框且有纹理缩放警告。15d 的测试变量与 Windows 宏重名，改名后重编。15e/f 生成独立小图，首帧即有图，警告已消除。影片 6.97 秒。两版各 7 项通过，startup、desktop、panel 各 3/3，分别 38.45 和 37.22 秒。
- 修改 Avatar、Chat、Preferences、art.h、wallpaper.cpp、panel、window.cpp 和 tests 下的 visual、journey、panel。图片提供器在正式和测试窗口走同一注册路径，检查不合法请求、尺寸、深浅色和缓存。 关闭截图的 dry-15f 另测 visual、journey 共 2/2，51.17 秒。
- 自评 15/15/10/10/9/9/10/5/5/9，合计 97。高分只反映上述视觉维度。完整浏览后还发现，空聊天区重复标题，首次连接时有不可选的证书来源，换机入口也放错了位置。下一轮调整首次使用和账号操作。

## 16 · 第一次连接、登录与换机

[原连接](screenshots/round-16/network-before.webp) · [首次连接](screenshots/round-16/network.webp) · [原登录](screenshots/round-16/login-before.webp) · [新登录](screenshots/round-16/login.webp) · [更换设备](screenshots/round-16/recover.webp) · [确认](screenshots/round-16/confirm.webp) · [提示残留](screenshots/round-16/error-before.webp) · [修正](screenshots/round-16/error.webp) · [空对话原状](screenshots/round-16/empty-before.webp) · [新版](screenshots/round-16/empty.webp)

- 无内置证书时原本要看两项单选和“恢复默认”，而且换机藏在连接设置里。现在首次打开只填地址、端口和管理员提供的证书。保存后聚焦用户名，有记住的用户名时聚焦密码。换机入口从两次点击减为一次。新确认框写明账号和旧设备影响。原检查仍由业务层执行，既不预装演示证书，也不保存密码。空聊天页去掉了重复的白色标题栏。
- 修改 Chat、notice.cpp、panel、tests/visual.cpp、tests/panel.cpp 和 tests/journey.cpp。16a 通过 5 项与 3/3 冒烟。扩展场景 forms-16pre 实际复现错误密码跟到注册页。16b 切换表单只清除输入错误，证书错误仍显示，文案分为原因和处理办法。实测旧地址设置可读、还原后无证书不能登录、错误及过期证书被拒绝。注入一次性测试值，验证倒数一位缺失时不能继续，打开换机确认未提交，Esc 返回后切回登录清空两项凭据。该图只验证操作，没有在真实账号上换机。
- 16b 界面 5 项通过，启动、桌面和面板 3/3，43.63 秒。视频 9 秒，复查换机、身份警告、重连的开头和过渡帧。
- walk-16 首次点群聊未切换，16c 在联系人悬停后没点到资料入口。增加首帧检查、记录目标位置，并把鼠标移到动作图标核对悬停后再点。16d 群聊行在前后两帧位置相同，原偶发误点原因尚未确定。真实双端 26.14 秒通过，24 次切换零空白，12 条消息依次送达耗时 1155 毫秒。关闭截图再测 dry-16d 的 visual、journey 2/2，59.73 秒。800×600 有一次 DelegateModel::cancel 索引警告，保留日志并跟进。
- 自评 15/15/10/10/9/9/10/5/5/8，合计 96。首次配置还需要管理员提供地址和证书。下一轮检查搜索结果的姓名、空白大弹层、键盘选择和上述列表警告。

## 17 · 按人和消息搜索

[原结果](screenshots/round-17/old.webp) · [相同关键词](screenshots/round-17/search.webp) · [原空状态](screenshots/round-17/empty-before.webp) · [无匹配](screenshots/round-17/empty.webp) · [多条](screenshots/round-17/two.webp) · [方向键选择](screenshots/round-17/keys.webp) · [对方所见](screenshots/round-17/from.webp) · [自己所见](screenshots/round-17/mine.webp) · [查图片](screenshots/round-17/file.webp)

- 旧版只给消息时间和正文，单条结果下还空着近半屏。新版把头像、姓名、原消息时间放到结果里，可以选中复制，先显示最近的匹配。内容按纯文本渲染。每批检查最多 128 条本机消息，文件只搜名字。改词时隐藏旧结果。切换会话、清空聊天、锁定、断开后拒绝迟到的查询。弹层顶边固定，下方随结果数量收缩。
- 修改 Chat、panel、tests/visual.cpp、tests/journey.cpp。Ctrl+K 定位会话，Ctrl+F 进入当前聊天的记录。在联系人页都查找好友。上下键选择，回车进入，Esc 清除。筛选条件为空时回车不会自动打开列表首项。17a 场景 5 项通过和 3/3 冒烟，40.26 秒。walk-17a 输入后立即回车没有切换到群聊，原来的屏幕行还未完成更新。17b 改为校验实际关键词和当前数据索引，保留不等画面刷新的回车测试。
- walk-17b 27.66 秒通过，24 次切换零空帧，12 条依次送达 1091 毫秒。同一个群消息在发送方显示“我”，另一端显示林小满。私聊可按文件名和正文找到记录。弹层里按 Ctrl+K 不抢焦点，草稿未发送，切换后没有前一人的搜索结果。17b 场景 5 项通过，33.29 秒。查找弹层连续帧 0、114、239、354 毫秒，包含在 9.4 秒录屏中。 启动、桌面和面板 3/3，44.43 秒。
- 自评 15/15/10/10/10/9/10/5/5/8，合计 97。键盘可完成查找，仍需验证长记录切换时的视图缓存问题。下一步专测视图切换与滚动。

## 18 · 长记录切往短聊天的第一帧

[滚动中的长记录](screenshots/round-18/long.webp) · [旧首帧](screenshots/round-18/first-before.webp) · [旧稳定帧](screenshots/round-18/settled-before.webp) · [仍有多余按钮](screenshots/round-18/arrow.webp) · [新首帧](screenshots/round-18/first.webp) · [新稳定帧](screenshots/round-18/settled.webp)

- 第 16 轮发现一次 Qt 取消旧行的索引警告。核对 Qt 源码后，把消息区默认异步缓存 320 改成上下各 112 个逻辑像素的同步绘制范围，保留行复用。新增 96 条私聊和 8 条群聊来回切换 16 次的测试，自动检查截屏的第一帧能否看到最后一条、按钮是否错误出现、旧行能否参与新页面操作。出现相同的索引警告直接判失败。
- 修改 Chat、src/network/CMakeLists.txt、tests/visual.cpp。18pre 发现旧行仍带私聊标识，18pre2 中 16 次共记录到 29 个仍标记为可见的旧对象。对应截图没有发现旧私聊正文，不能据此判定它们已经被绘制。现按是否处于复用池、所属会话与索引共同控制可见性和可用性。旧警告在新用例改前也没有稳定重现，不能断言彻底消失。
- 18a 禁用预取后翻页到底失败。18b 加同步绘制范围后恢复翻页，仍有 16 次第一帧显示顶部。18c 记录到窗口消息区高 450 时，行高总和一开始只有 338，排版结束才超出窗口。18d 在自动跟随且没有手动滚动时，按末行实际位置贴底。首次和第二次上翻后原消息仍在第 74 像素。18e 还修复了已到底却短暂闪出向下箭头的问题。硬件渲染下 16 次首帧全部正确。0、93、164、238 毫秒的连续帧中末条消息没有跳动。视频 4.6 秒。五项通过，启动、桌面与面板 3/3，43.62 秒。
- 无截图 dry-18e 的 visual、journey 2/2，83.28 秒。24 次真实切换无空白，12 条消息 1477 毫秒依次送达。三次 512 条记录的滚动实测见[性能表](performance.md)。
- 自评 15/15/10/10/10/10/10/5/5/8，合计 98。合成数据上仍有每条回执都重建整个联系人列表的开销，下一步检查该开销和窄窗口键盘操作。

## 19 · 群里回复谁与键盘菜单

[原群聊](screenshots/round-19/group-before.webp) · [现群聊](screenshots/round-19/group.webp) · [旧回复栏](screenshots/round-19/before.webp) · [新回复栏](screenshots/round-19/reply.webp) · [窄窗](screenshots/round-19/compact.webp) · [保留草稿](screenshots/round-19/cancel.webp) · [菜单前](screenshots/round-19/menu-before.webp) · [菜单后](screenshots/round-19/menu.webp) · [联系人前](screenshots/round-19/contacts-before.webp) · [联系人后](screenshots/round-19/contacts.webp)

- 群聊的引文只有文字，无法认出同事在回复谁。在 Chat.qml 和 panel.h/.cpp 中，群聊引文及回复栏显示原作者，找不到唯一匹配时不猜名字，历史引文显示“较早的消息”。搜索列表可用 Shift+F10 打开当前行菜单，Esc 回输入栏或取消引用，保留草稿，避开输入法选词。
- 新增 tests/visual.cpp 和 tests/journey.cpp 覆盖同号与缺失原文、三种起始焦点和双方显示。19a 五项通过，20.74 秒，冒烟 3/3，43.43 秒。walk-19a [选回复后](screenshots/round-19/lost.webp)按回车，预期记录增到两条却只有一条。带焦点日志的 walk-19pre 31.04 秒通过，隔离测试也三次通过，首个失败的根因尚不能确定。19b 在菜单完全关闭时确保将焦点交给输入框，五项通过，42.79 秒，冒烟 3/3，42.98 秒。发现菜单打开时丢失行选框，取消引用时输入栏突然塌下。
- 19c 让选框持续到菜单关闭，回复栏过渡 165 毫秒。对照 0、45、105、279 毫秒的收起帧与 0、27、67、396 毫秒的展开帧，输入栏高度逐步变化。视频 11.20 秒。五项通过，43.09 秒，启动、桌面和面板 3/3，44.42 秒。walk-19c 30.48 秒通过，[输入框有焦点](screenshots/round-19/ready.webp)，回车后只发出一次，[发送端](screenshots/round-19/sent.webp)和[另一端](screenshots/round-19/received.webp)看到对应的作者。24 次切换无空白，12 条消息按序送达共 1307 毫秒。
- 自评 15/15/10/10/10/10/10/5/5/8，合计 98。小窗键盘操作与群聊阅读更明确。下一步检查 Windows 关闭动画时的设置反馈及列表处理开销。

## 20 · 系统动画偏好与长记录刷新

[系统减少动画时的旧开关](screenshots/round-20/before.webp) · [现开关](screenshots/round-20/managed.webp) · [可自行选择](screenshots/round-20/free.webp) · [旧长记录](screenshots/round-20/busy.webp) · [新长记录](screenshots/round-20/history.webp) · [上滑](screenshots/round-20/scroll.webp) · [回到底部](screenshots/round-20/latest.webp)

- motion-20pre 复现界面收到系统要求、实际动画已关闭，设置却显示未勾选。quiet-20pre 的两个独立启动用例中，普通启动通过，带减少动画参数的程序退出码为 1。修改 window.cpp、Chat.qml、Lock.qml、Preferences.qml、Toggle.qml、tests/startup.cpp 与 tests/visual.cpp。现在识别第一个启动参数，回到前台时只读查询系统偏好。系统或启动参数生效时显示来源，锁定开关，恢复后保留个人选择。用测试窗口切换同一上下文值验证两种偏好，没有更改电脑设置。
- desktop.cpp、panel.cpp 的固定字符串与临时排序表减轻每条回执反复读取联系人字段的成本。新增置顶与同时间排序用例。三次同负载的回执刷新中位数再取中位数，3.650 毫秒降为 1.840。443 个滚动间隔里有 1 个超过 33.34 毫秒。原始统计与局限见[性能表](performance.md)。
- 20a 五项通过，38.72 秒，三项冒烟 47.57 秒。20b 五项通过，40.57 秒，启动、桌面与面板 3/3，42.18 秒。对照设置帧 0、83、131、241 毫秒，恢复正常动效后能看见按钮与底色渐变。视频 11.17 秒。比较长记录，消息位置、排序与回到底部按钮正常。
- 自评 15/14/10/10/10/9/10/5/5/9，合计 97。对照双端实测截图时看到“已保存到本机”与气泡文字重复，偶尔遮住接收时间。这是需要处理的可读性问题，以下一轮修复和复测为准。

## 21 · 文件保存反馈不挡消息

[旧收图](screenshots/round-21/before.webp) · [新收图](screenshots/round-21/received.webp) · [旧文件](screenshots/round-21/files-before.webp) · [新文件](screenshots/round-21/files.webp) · [旧短提示](screenshots/round-21/short-before.webp) · [新短提示](screenshots/round-21/short.webp) · [长提示](screenshots/round-21/long.webp) · [再保存](screenshots/round-21/again.webp) · [恢复窗口前版](screenshots/round-21/active-before.webp) · [恢复窗口后版](screenshots/round-21/active.webp)

- walk-21pre 在下载完成后遇到重复提示，实际覆盖右下角的部分时间，新增断言失败。修改 Bubble、Chat、panel.cpp/.h、tests/journey.cpp 和 tests/visual.cpp。仅在附件验证并落盘后才提供反馈。在屏幕上的附件以本机标记反馈，找不到对应可见行时，短提示在标题栏显示。通知和长提示在输入区上方单占一行。连续两份文件只给已保存的那份加标记，同一文件再保存不挤掉其他标记。安全警告仍需手动确认。
- walk-21a 两端收图和文本通过，27.89 秒。21a 五项通过，42.29 秒，冒烟 3/3，44.11 秒。21b 四项通过，18.07 秒，冒烟 3/3，42.14 秒，但恢复后有重复提示，移除缩略图时有一次气泡宽度循环警告。改用独立字体度量，重新激活时确认文件气泡是否可见并撤掉已完成的提示。增加对绑定循环的失败断言。
- 21c 四项通过，17.89 秒，冒烟 3/3，44.09 秒，未再报循环。800×600 下标题、更多菜单、长消息、输入框互不重叠。视频 3.63 秒，抽看短提示 0、21、50、83 毫秒和长提示 0、37、97、127 毫秒。walk-21c 27.35 秒通过，下载后逐字节比较原件，保存标记和时间在两端截图中均符合预期。
- 自评 15/15/10/10/9/10/10/5/5/9，合计 98。文件图标还无法告诉收件人如何保存。下一步在保留右键和保存确认的基础上，让收件人点击一次即可选保存位置。

## 22 · 文件图标可以直接保存

[原图片](screenshots/round-22/before.webp) · [现图片](screenshots/round-22/ready.webp) · [悬停](screenshots/round-22/hover.webp) · [原文件](screenshots/round-22/wait.webp) · [现文件](screenshots/round-22/files.webp) · [右键](screenshots/round-22/menu.webp) · [重复提示](screenshots/round-22/duplicate.webp) · [保存完成](screenshots/round-22/image.webp) · [两份文件](screenshots/round-22/both.webp) · [再次保存](screenshots/round-22/action.webp) · [传输](screenshots/round-22/transfer.webp) · [中断](screenshots/round-22/pause.webp)

- 修改 Bubble、Glyph、Chat、tests/visual.cpp 与 tests/journey.cpp。把不可点的附件图形换成 37 像素的同位置按钮。待保存附件显示向下箭头，已保存或自己发出的附件悬停时才变成箭头。本人发出的文件仍可从右键菜单另存。两条路径使用同一目标、文件过滤与保存确认。上传时与等待重试时都不可发起新保存。
- walk-22a 文件内容已核对，但快捷入口触发的页面重新布局使顶部成功提示重复。22b 以可见行和是否跟随末行判断，在缩略图展开后重新检查，不用固定延时。walk-22b 28.90 秒通过。收图片从两次点击和一个菜单变为一次点击，文本文件两种方式都实测。仍有一次保存窗口，测试由 Qt 接受建议路径。1 个图片文件和 2 个文本文件都与原件逐字节相同。24 次切换零空白，12 条消息 1095 毫秒按序送达。
- 22b 导航、菜单、翻页共五项通过，25.53 秒，冒烟 3/3，43.09 秒。13.70 秒视频里，0、52、83、136 毫秒的保存入口逐步加深。0、86、141、198 毫秒的图片预览渐入，消息位置不动。无截图 dry-22b 的界面与双端测试 2/2，67.48 秒。
- 自评 15/15/10/10/10/10/10/5/5/9，合计 99。操作收进图标，仍保留必要确认。按流程记录，退出再登录仍需点密码框，接下来检查登录焦点和管理员提供的连接资料如何填写。

## 23 · 连接地址与退出后再登录

[原登录](screenshots/round-23/before.webp) · [第一次调整](screenshots/round-23/faint.webp) · [现登录](screenshots/round-23/focus.webp) · [原夜间](screenshots/round-23/night-old.webp) · [现夜间](screenshots/round-23/night.webp) · [原设置](screenshots/round-23/old.webp) · [现设置](screenshots/round-23/connection.webp) · [输错端口](screenshots/round-23/error.webp)

- walk-23pre 在退出后密码框无光标处失败，22.54 秒。改 Chat、Press、panel.cpp/.h、tests/visual.cpp 与 tests/journey.cpp。现在登录资料不全时主按钮置灰，重新登录可直接打密码按回车。地址允许一次填入端口，按回车跳到证书路径。分开填写依然有效。保留主动选择可信证书的要求，输入错误原地指出。
- walk-23a 运行中 Windows 进入待机，事件 506 和 507 记录本地 21:32:43 至 22:06:48，测试在恢复时报告超时 2058.92 秒。编译授权也在这段时间超时。保持 90 秒的测试上限。恢复后 23a 界面五项通过，41.38 秒，冒烟 3/3，40.27 秒。浅色和深色下按钮文字都过淡。walk-23b 第 7.71 秒发现整行填入后端口还是默认值，修正属性重名，增加输入、删除、回车、取消与 10 种错误写法的断言。两套界面测试遇到来自 QML 文件的运行警告会失败。
- walk-23c 双端通过，27.49 秒。用输入事件整行填写，打开至保存用两次点击和一次回车，分开填写用四次点击。再登录零点击。24 次切换没有空白，12 条消息 853 毫秒按序送达。23c 界面六项通过，40.67 秒，冒烟 3/3，39.74 秒。禁用主按钮改为实色浅底和次级文字，昼夜对比度 5.06 和 5.24 比 1。11.57 秒视频抽看更换设备确认 0、131、176、255 毫秒和切换配色 0、54、166、269 毫秒，按钮和文字位置稳定。
- 自评 15/15/10/10/10/10/10/5/5/9，合计 99。首台设备仍要从管理员获得可信资料，不能靠默认信任省去这一步。接下来用完整流程、两种绘制方式和全部缩放检查候选版本。

## 24 · 群重发的收件范围

[原确认](screenshots/round-24/before.webp) · [菜单](screenshots/round-24/menu.webp) · [现确认](screenshots/round-24/confirm.webp) · [群变化](screenshots/round-24/changed.webp) · [八种状态](screenshots/round-24/states.webp) · [双端排队](screenshots/round-24/queued.webp) · [过期](screenshots/round-24/expired.webp) · [暗色确认](screenshots/round-24/resend.webp) · [新旧并存](screenshots/round-24/resent.webp) · [收件端](screenshots/round-24/after-expiry.webp)

- review-1 实拍检查 800×600 的群重发框，标题“向当前群成员新发”难懂，确认时没有目标群名。review-1、review-1nav、review-1state 各五项通过，41.40、25.25、11.91 秒，冒烟 3/3，38.48 秒。看菜单、侧栏、收发、已读连续帧后，继续改 Chat、panel.cpp/.h、messenger.cpp/.h、tests/groups.cpp、tests/visual.cpp 与 tests/journey.cpp。
- 现在用问句、群名和头像表明发送目标，提醒后加入的群友也可能收到。无发送权限就不显示此操作。确认期间群版本或权限变化时，按钮停用并提示重新核对。界面和发送线程分别检查，发出前仍经过原有身份、权限和加密流程。协议、历史格式、群消息原记录都没有改动。
- 首次编译遇到测试局部变量同名，改用独立作用域。resend-24b 的 groups_state 与 group_delay 2/2，40.11 秒。三人测试里原版本允许重发并产生独立记录，第三人加入后旧版本被拒绝。24a 发现测试在菜单刚创建时就点击，连续帧没出现重发框。改为先断言菜单已展开且位于窗内。24b 五项通过，33.72 秒，冒烟 3/3，40.24 秒。12.33 秒视频检查重发框 0、123、179、256 毫秒与两种详情框，未见错位。
- walk-24c 33.46 秒通过。实际收件端退出后，在临时服务器推进过期扫描。旧消息由单勾变为划线时钟。开启减少动画，用右键、菜单、确认共三次点击，重发后旧状态保留。收件人重新登录只收到新记录。24 次切换零空白，12 条按序送达用 905 毫秒。
- 自评 15/15/9/10/10/10/10/5/5/9，合计 98。两端实图对比时看到自己发的群消息在左栏也写出全名。下一轮区分自己的发言与群友发言，给摘要留足空间。

## 25 · 会话摘要优先保留正文

[长昵称之前](screenshots/round-25/before.webp) · [现在](screenshots/round-25/after.webp) · [最小窗口之前](screenshots/round-25/small-before.webp) · [现在](screenshots/round-25/small.webp) · [四成宽](screenshots/round-25/fixed.webp) · [按字宽](screenshots/round-25/fit.webp) · [草稿之前](screenshots/round-25/draft-before.webp) · [现在](screenshots/round-25/draft.webp) · [本人之前](screenshots/round-25/self-before.webp) · [现在](screenshots/round-25/self.webp)

- 24c 的双端实图里，自己的发言重复全名，草稿旁还显示上条的双勾。25pre 用 14 字的昵称复现问题，800×600 和 700×520 都看不到正文。改 Chat、panel.cpp、tests/visual.cpp、tests/journey.cpp。发言人和内容分开测量，自己的名字简写为“我”。草稿和邀请显示时不出现上一条的勾，切回聊天后恢复。未改动消息回执。
- 25a 嵌套布局触发递归排列警告，末行定位和摘要断言也失败。改成拿到外层分配的宽度后直接定位，两段文字独立省略。25b 界面五项通过，18.02 秒，冒烟 3/3，39.43 秒。但固定四成宽会让原本能放下的 Leo Chen 被截短。25c 能保留至少 66 像素且人名不超过一半时按实际字宽显示，过长时限制在 38%。最小窗能同时看见昵称开头、“北门见”和置顶图标。
- 25c 界面五项通过，18.31 秒，冒烟 3/3，39.43 秒。1.80 秒视频抽查切换 0、89、137、258 毫秒和取消回复 0、44、127、344 毫秒。walk-25c 两端 33.08 秒通过。24 次切换无空白，12 条消息 900 毫秒有序送达，过期和重发结果保持分离。双端使用临时账号，颜色与时刻可变，和固定场景分开对比。
- 自评 15/15/10/10/10/10/10/5/5/9，合计 99。已验证昵称、草稿、切换和收件侧显示，仍需在所有缩放和不同渲染方式下独立复查。

## 26 · 原页退出时收起旧菜单

[断线首帧改前](screenshots/round-26/before.webp) · [改后](screenshots/round-26/after.webp) · [文件菜单](screenshots/round-26/active.webp) · [仍在淡出](screenshots/round-26/fade.webp) · [遮挡登录](screenshots/round-26/blocked.webp) · [正常登录](screenshots/round-26/login.webp) · [切换联系人](screenshots/round-26/contacts.webp) · [切换到群](screenshots/round-26/group.webp)

- 整页复查 qa-desk 2 项通过、3 项失败，107.76 秒。群聊截图未稳定，接着菜单没打开、注册没切换、重连图标未转动。qa-cpu 3 项通过、2 项失败，266.76 秒，切第二张壁纸未稳定，后续菜单与登录点击失败。此时的登录图叠了消息菜单。未查到同期休眠事件，两次耗时异常的原因未确定。保留日志，不把失败归结为显卡。新增抓帧次数和窗口曝光日志，稳定标准和 3000 毫秒限制均保持不变。
- 改 Chat.qml、tests/visual.cpp。26pre 在独立场景重现旧菜单可用。切到登录后 0、44、119、170 毫秒仍能看见“复制文件名”。26a 禁用菜单后仍有淡出，登录初帧和 53 毫秒帧都有残影，稳定和再次打开断言未通过。26b 在中断时直接去掉该次关闭动画，平时照常淡出。测试在最后一条确实进入视区时右击，额外检查离线信号返回时菜单已经不可见。
- 26b 在断线、转到联系人、更换聊天对象、锁定四种情况验证旧操作不可用，3 项通过，3.67 秒，冒烟 3/3，40.83 秒。1.50 秒视频中，第一组 0、43、114、162 毫秒均无旧菜单，后两组分别看到联系人和新群聊。qa-desktop 硬件绘制 6 项通过，46.94 秒，复查断线 0、80、142、216 毫秒。qa-cpu2 软件绘制 6 项通过，27.17 秒。
- 自评 15/15/10/10/10/10/10/5/5/8，合计 98。中断时不再混用两个页面的操作，但还需检查设置下拉框、锁口令和文件窗口是否有类似问题。

## 27 · 断线后收起设置和文件窗口

[中断后原状](screenshots/round-27/before.webp) · [现在](screenshots/round-27/after.webp) · [自动锁定](screenshots/round-27/open.webp) · [中断首帧](screenshots/round-27/first.webp) · [改后首帧](screenshots/round-27/gone.webp) · [通知设置](screenshots/round-27/notifications.webp) · [原通知首帧](screenshots/round-27/blocked.webp) · [新首帧](screenshots/round-27/clean.webp)

- 27pre 在应用锁表单中断线，登录页上仍然能操作原表单。Esc 也没有交给该表单。通知选择器最后会收起，但第一帧仍能看到选项。walk-27pre 两个本机账号分别在“另存为”和选择附件时退出，36.92 秒失败，两个窗口都没关闭。测试主动关闭，均未接受文件。
- 调整 Chat、Selector、tests/visual.cpp、tests/journey.cpp 和 src/network/CMakeLists.txt。中断先关闭会话相关操作，清空文件目标。保留登录页需要的连接和换机确认。设置下拉框保留展开、箭头和悬停动画，关闭时立即移除。新增 ui_exit 检查。确认关闭应用锁时断线，三个口令栏均清空，仍启用应用锁且保留原有 5 分钟设置。
- 27a 软件绘制 5 项通过、1 项失败，通知选项仍留在首帧。walk-27a 33.02 秒通过，退出时两个文件窗口均关闭，旧的收件人和消息编号清除，没有写入或发送动作。27b 图形加速 2 通过、5 失败，弹窗未打开，下一项复用了旧锁状态。27soft 5 通过、1 失败，仍是通知首帧。增加独立清理、点击范围和帧数诊断。
- 27c 软件绘制 6 项通过，6.29 秒，冒烟 3/3，105.56 秒。2.43 秒视频中通知的 0、42、129、199 毫秒与锁的 0、72、121、194 毫秒均无旧表单。27d 同一图形后端的基础绘制循环 6 项通过，28.95 秒，默认多线程循环 2 通过、4 失败，79.07 秒。窗口活动且已曝光，弹窗透明度停在零，后 3 项都无新帧。没有修改断言或延时。
- 自评 15/15/10/10/10/6/10/5/5/7，合计 93。交互目标与隐私清理已通过两端和软件绘制检查，图形加速的弹窗停顿需要进一步定位。

## 28 · 活动窗口里的弹层停在透明首帧

[原路径](screenshots/round-28/before.webp) · [相同点击](screenshots/round-28/after.webp) · [锁定时间](screenshots/round-28/lock.webp) · [断线首帧](screenshots/round-28/first.webp) · [209 毫秒](screenshots/round-28/last.webp) · [换会话](screenshots/round-28/changed.webp)

- 原更新方式下，选中“隐私与安全”后背景仍停在“常规”，标题半透明，点击通知下拉框没有选项。28pre 在普通窗口记录到 2 次提交帧，选择框透明度为 0，2 项通过 1 项失败，38.018 秒。先后切换图形后端、呈现方式与刷新通知，包含失败的完整数据见[性能记录](performance.md)。
- window.cpp、frames.h 与 tests/visual.cpp 在创建界面之前选择 Qt 自带的窗口更新计时器。保留显卡和线程模式，限定 Windows 的 Qt 6.12 系列，已有显式设置优先。更新时机由 Qt 处理。新增相同尺寸的登录、注册、私聊、文件、群成员、联系人和设置明暗对照。测试失败才保存合成通知场景的原图。
- 28a 用显卡绘制，6 项通过，12.943 秒。菜单和设置选中项都完整出现。比较锁定菜单断线后 0、81、130、209 毫秒与换会话 0、121、176、251 毫秒，未见前页操作残留。28c 同一路径 4 项通过，15.629 秒，滚动 198 个间隔最长 15.50 毫秒。
- 28a 冒烟 2/3。启动和桌面分别用 14.47、18.28 秒。面板通过群聊场景后在 90.89 秒被原 90 秒上限终止。diag-28 单独测量面板 10 项通过，68.143 秒。没有调整测试限制。28b 单独复验三项通过，分别为 0.50、6.12、26.03 秒，总计 32.66 秒。耗时波动的具体原因未确认。
- 自评 15/15/10/9/10/9/9/5/5/7，合计 94。图形路径恢复，仍需处理群聊顶部定位。28b 虽然通过，日志中有三次 topMargin 绑定循环。并排检查还发现深色插画的树干、湖面和太阳相互透出，下一步分别修正。

## 29 · 窗口高矮变化时首帧保留最新消息

[图片截断，文档不见](screenshots/round-29/before.webp) · [末条文件完整](screenshots/round-29/after.webp) · [放大时留空](screenshots/round-29/space.webp) · [改后紧贴底部](screenshots/round-29/compact.webp) · [预览首帧](screenshots/round-29/first.webp) · [预览完成](screenshots/round-29/ready.webp) · [消息详情](screenshots/round-29/details.webp)

- 28b 的群聊出现 3 次列表边距绑定循环。29pre 交替载入短记录、长记录和图片附件，发现 5 次首帧不贴底。其中 1 次是新消息还处于 9 像素的入场位移。29probe 在原有落点检查之外，进一步要求新消息完全显示后才打开图片。8 次换尺寸仍有 4 次末条文件不可见。1024×600 第一帧只显示半张图。
- 改 Chat.qml、tests/visual.cpp、tests/panel.cpp、src/network/CMakeLists.txt。加入 alignment 检查，面板测试出现绑定循环直接失败。29a 用延后绑定，在短聊天放大为 740×744 时留下 144 像素空隙，4 项通过 1 项失败。撤下该方案。改为高度变化时同步校正边距和可见末行，重入时合并到下一次事件处理。用户正在翻阅历史时不强制跟随。
- 29b 软件绘制 6 项通过，10.058 秒。29c 显卡绘制 6 项通过，48.360 秒，冒烟 3/3，60.93 秒，面板的 10 项检查没有绑定警告。两组各 16 次换聊天没有旧气泡或错过末行。29b 换页帧 0、60、91、149 毫秒均有最新消息。29c 的私聊详情和群详情可连续观察，但切换录制只采到 1 帧，另两段抓图超过 4 秒，不能用于判断速度。正式录像应单独检查帧序列。
- 自评 15/15/10/9/10/9/9/5/5/8，合计 95。首帧和末行定位已稳定。仍有深色插画透叠和图片已保存却闪白一帧的问题，分别继续处理。

## 30 · 深色登录、注册和锁屏的夜景

[原深色版](screenshots/round-30/before.webp) · [独立夜景](screenshots/round-30/after.webp) · [注册](screenshots/round-30/register.webp) · [原锁屏](screenshots/round-30/lock-before.webp) · [现锁屏](screenshots/round-30/lock-after.webp) · [浅色锁屏](screenshots/round-30/lock-day.webp) · [紧凑窗口](screenshots/round-30/compact.webp) · [浅色对照](screenshots/round-30/day.webp)

- 夜间登录图中树干穿过前景，河流与山脚交叉，后山透进月亮。30pre 取月面及前方山脊的同一对采样点，绿色通道仅差 7 级，新增的遮挡检查失败，后续回复菜单也因前置流程中断未打开。2 项通过、1 项失败。出现该前置错误时改为及时结束该项，不再继续执行关联动作。
- 改 Landscape.qml、tests/visual.cpp。每层使用独立实色。保留白天飞鸟，晚上使用稀疏星点和更深的远山。1280×720 测得绿色通道相差 122 级，日间仍为 73 级。800×600 和应用锁的明暗画面中层次完整，未覆盖表单。登录、注册和应用锁使用同一插画。
- 30a 软件绘制 4 项通过，46.314 秒。换机确认的 0、73、122、196 毫秒帧显示遮罩和弹层过渡，主题切换 0、73、150、245 毫秒后开关和壁纸状态一致。启动和面板通过，三端桌面测试触发原 60 秒超时，计时 63.16 秒。单独诊断退出码为 0，细分原因未确认。
- 30b 显卡绘制 3 项通过，15.179 秒，两个色差与软件绘制相同。原三项冒烟 3/3，60.97 秒。没有调整超时。
- 自评 15/15/10/10/10/9/10/5/5/8，合计 97。夜景遮挡修正。图片刚保存时的白块仍需处理，同时检查预览留存范围。

## 31 · 图片显示从第一帧开始

[原首帧](screenshots/round-31/before.webp) · [现首帧](screenshots/round-31/after.webp) · [显卡首帧](screenshots/round-31/gpu.webp) · [打开](screenshots/round-31/open.webp) · [放大](screenshots/round-31/zoom.webp)

- 文件通过检查并保存以后，气泡先撑出白块，再异步加载。31pre 读取第一帧时图片状态仍为 Loading，中心像素为纯白，2 项通过、1 项失败，1.331 秒。
- 改 src/network/previews.h、previews.cpp、panel.cpp、panel.h、Bubble.qml、Chat.qml、CMakeLists.txt、tests/panel.cpp、tests/visual.cpp。仅复用本机生成的小图，按最早保存的顺序淘汰，最多 24 张。验证尺寸、大小、重复更新、按会话清理和清空。保留校验、导出与文件提示之间的先后关系。图片只在引擎内部按序号查找，预览放大仍使用小图。
- 31a 软件绘制 7 项通过，50.745 秒。31b 显卡绘制 5 项通过，39.908 秒。两个首帧都是 Ready，相同位置的红绿蓝为 203、146、130。原三项冒烟两次均为 3/3，分别 53.60、64.79 秒。坏数据测试刻意输入损坏的图片，底层读图器报告 Read Error，测试确认没有替换旧图。
- 软件绘制查看了打开的 0、86、143、220 毫秒，放大的 0、81、164、251 毫秒、缩小的 0、82、163、250 毫秒，关闭的 0、52、109、161 毫秒。图像一直存在，遮罩、位置和尺寸依次变化。31a 录制 17.7 秒、531 帧。显卡抓图在关闭时花了 1.983 秒，不能用它估算动画实际播放速度。
- 两个本地测试账号走完整个流程，walk-31 通过，用时 48.30 秒。逐字节核对收到的文件，关闭两个保存和打开窗口后都没有误触发操作。
- 自评 15/15/10/10/10/9/10/5/5/9，合计 98。补齐第一帧和缓存容量检查，仍需验证退出账号后是否显示上一次的内容，以及不同显示器上的动画。

## 32 · 重新登录后自己决定先读哪一条

[原先直接打开群聊](screenshots/round-32/before.webp) · [现在先看未读](screenshots/round-32/after.webp) · [手动打开群聊](screenshots/round-32/selected.webp) · [重新打开文件消息](screenshots/round-32/reopened.webp) · [登录页](screenshots/round-32/loggedout.webp) · [断线残影](screenshots/round-32/old.webp) · [现在的第一帧](screenshots/round-32/closed.webp)

- walk-32pre 在两个本机账号中选中群聊后退出一个。登录页未显示会话内容，但界面数据里还留了 2 条消息、1 位联系人、2 个会话和原选择。离线期间收到群消息，再次登录同一账号后直接显示 3 条消息，原图预览仍可用。退出后记录数检查失败，46.79 秒。这是同一账号的界面状态延续，没有测试其他人访问该账号。
- 改 panel.cpp、Chat.qml、tests/journey.cpp、tests/panel.cpp。退出后清空窗口内的旧内容、引用、预览和文件目标。保留本资料中待确认或待重试的发送，普通记录重新从本机加密历史加载。主动退出停止当前文件操作。自动重连期间不重置当前会话。
- walk-32a 36.09 秒通过。登录页的三个列表计数均为零。重新登录后不选中会话，列表有 1 条未读，对方为灰双勾。主动打开群聊后未读为 0，出现新消息分隔线，对方为蓝双勾。walk-32b 加入待送达和过期消息并存时的重新登录检查，保留两条记录各自的编号、顺序和状态。启动、桌面、双账号、面板 4/4 通过，共 105.21 秒。
- 32a 又发现关闭动画有时先于状态绑定更新。应用锁表单在 0、90 毫秒仍位于登录页上方，195 毫秒时消失，解除应用锁的弹层也没有立即消失，5 项通过、2 项失败。增加显式退出标志，让弹层在关闭前先停用过渡。32b 的 0、73、127、201 毫秒均只剩登录页，解除锁定检查通过。随后系统取 3 帧花了 11.499 秒，未达到原稳定要求，6 项通过、1 项失败。
- check-32 单独运行原 ui_exit，6 项通过，4.55 秒。32c 软件录制 7 项通过，21.373 秒。查看断线、通知、锁、切换共 16 帧，首帧不再残留旧操作。32d 显卡录制 6 项通过、1 项失败，通知关闭后 6.483 秒仅抓取 4 帧，未达到连续稳定要求。32e 关掉额外录制，在本机 150% 显卡缩放下独立复验 7 项通过，15.014 秒。三次换会话各 16 次均无旧内容或错过末行。未放宽时间或修改断言。
- 自评 15/15/10/10/10/9/10/5/5/8，合计 97。消除提前阅读和登录后恢复旧预览。录制时仍有取帧不稳定的记录，下一轮要补发件方看不到所选图片的问题。

## 33 · 在发件方看见自己发的照片

[原发件方](screenshots/round-33/before.webp) · [现发件方](screenshots/round-33/after.webp) · [群聊发件方](screenshots/round-33/group.webp) · [接收方保存前](screenshots/round-33/pending.webp) · [接收方保存后](screenshots/round-33/received.webp) · [混合文件](screenshots/round-33/mixed.webp)

- walk-33pre 两个真实客户端中发件方只有图片图标，收件方保存后却能看到缩略图。另有手机照片被横放的问题。原版隐私检查 60.41 秒、双端流程 38.37 秒，分别因方向和本地图片检查失败。单测 4 通过、1 失败。合成竖图应为 78×156，实际读成 248×124。
- 改 filejobs.cpp、messenger.h、panel.cpp、previews.cpp、Chat.qml、Bubble.qml、tests/privacy.cpp、tests/panel.cpp、tests/journey.cpp。原件处理成功后，在工作线程里复用发件人已经打开的同一文件，检查尺寸、修改时间和格式。预览失败回退到文件图标。私聊和群聊都使用本机小图单独的编号，不把它认作一次下载。接收方仍必须完成验证和导出。相机拍摄方向在读图时校正，像素数和输入限制不变。
- walk-33a 的图片、方向和保存检查共 5 项通过，0.108 秒。文件格式与双端流程 2/2，分别 1.84、62.98 秒。两端的图片、保存图标与文本文件状态各自正确。33a 的窗口用例 5 项通过，72.254 秒，冒烟 3/3，80.41 秒。打开 0、87、141、221 毫秒，放大 0、81、167、243 毫秒，已读 0、73、146、207 毫秒。发送的 775 毫秒只录到一个不同画面，不能据此判断过渡。
- 33b 单独复查图片及聊天操作，4 项通过，28.362 秒。接收新消息与发送各录到 9 个不同画面。对比发送后 0、98、146、217 毫秒，发出的气泡由下至上逐渐显现，送达与已读各有 8 个画面。没有改变取帧或测试限时。
- 自评 15/14/10/10/10/9/10/5/5/9，合计 97。图片收发两端都能辨认，文件的时间仍独占一行，竖图和宽图会占用相同的固定区域。下一步检查文件的纵向间距和可见正文行数。

## 34 · 让照片和文件只占需要的空间

[固定宽图，原版](screenshots/round-34/before.webp) · [宽图和短文件](screenshots/round-34/after.webp) · [放弃的断行方案](screenshots/round-34/rejected.webp) · [竖图](screenshots/round-34/portrait.webp) · [紧凑视图](screenshots/round-34/compact.webp) · [文件名断在点号后](screenshots/round-34/old.webp) · [调整文件名换行](screenshots/round-34/updated.webp)

- 1024×680 同屏放一张宽图和三个文件。原来两条短文件各高 75，宽照片高 235，图上、图下都有空白。34pre 新检查 2 项通过、1 项失败，1.385 秒。第一次收紧后时间不再占整行，但文件信息末尾的“件”和“机”挤到了下一行，两个文件都高 68。34a 6 项通过、1 项失败，39.851 秒。放弃根据字形估算说明所需宽度的方案。
- 改 Bubble.qml、previews.h、previews.cpp、panel.cpp、src/network/CMakeLists.txt、tests/visual.cpp。用已解码小图的长宽比决定照片位置，附件的说明按排版结果测量。放得下才把时间移到说明右边。34b 4 项通过，3.212 秒。文件高 56、55，宽图高 148。700×520 的英文文件名把 .pdf 拆成两行。按可用宽度均分长标题，用光标坐标检查两个长文件名的后缀，保留文件名原文。新增独立用例 cipherchat.ui_files。
- 同步修正固定样例中已打开会话的列表摘要、发送标记与未读数，之前数据可能停在上一条。联系人、正文、图片、文件、主题和窗口保持原样。34c 软件绘制 6 项通过，37.069 秒。启动、桌面和面板 3/3 通过，55.11 秒。查看图片打开 0、58、146、197 毫秒，收发各四帧，已读 0、76、148、197 毫秒。动作有过渡，图像完整，时间和正文未重叠。
- 显卡绘制分别在 125%、150%、175%、200% 通过 3、5、3、3 项，8.308、35.876、5.560、4.279 秒。对比各档长文件名与照片。与第一版相比两条短文件和宽图合计少占 126 个逻辑像素，照片方向和文件保存状态不变。极端文件名仍以完整保留原文和不超界为先。
- 自评 15/15/10/10/10/9/10/5/5/9，合计 98。窄屏也能同时辨认标题、状态和时间。录制时的开销及实体辅助设备还需单列，下一步用固定场景和双账号实测，再按屏幕缩放逐档复查。

## 35 · 让窗口在停下来以后仍能及时响应

[改前，录制只得到首帧](screenshots/round-35/before.webp) · [改后，198 毫秒](screenshots/round-35/after.webp) · [改后，0 毫秒](screenshots/round-35/first.webp) · [72 毫秒](screenshots/round-35/middle.webp) · [124 毫秒](screenshots/round-35/almost.webp) · [原通知退出](screenshots/round-35/old.webp) · [现通知退出](screenshots/round-35/notice.webp) · [本机 150%](screenshots/round-35/native.webp)

- 复查第 34 轮。qa-a1、a2 分别 5 项通过，66.583、93.549 秒。qa-a3 的断线检查失败，9 通过、1 失败，25.368 秒。qa-a4 用显卡，7 项通过，18.762 秒。闭合菜单后可能卡在切回登录画面的开始。连续测试重现 3 次，时间花在两次截图之间。单独停留在密码框也能复现。移除聊天、网络和图形栈后，短计时器在空闲后重新创建仍出现 2.265 秒的停顿。见[详细对照](performance.md)。
- 改 guard.cpp、frames.h、window.cpp、src/network/CMakeLists.txt、tests/desktop.cpp、tests/journey.cpp、tests/panel.cpp、tests/visual.cpp。让测试和实际客户端的窗口初始化一致。把录制资料、回复、锁设置的起点移到触发操作时。记录每轮截图最长耗时和事件间隔。新增静置检查，原超时和判断不变。
- 单独调整 Qt 窗口更新间隔能改善光标，但 idle-35a 中通知和应用锁退出分别只录得一帧。保留这两张对照，不凭它们推断屏幕在整个期间都没刷新。最终沿用原来的应用锁 500 毫秒空闲检查周期，只在 Windows Qt 6.12 下改为精确定时。未采用额外窗口间隔参数。没有增加循环或常驻动画。
- p35-a 到 f 在 100% 和 150% 下合计通过 45 项，包括各自初始化和收尾。看了 32 个采样画面，首帧不再显示旧表单，接着底图渐显、焦点落在密码框。通知退出有 8 至 11 个不同画面，锁设置退出有 9 至 11 个。静置 6 次更新用时 2945 到 3016 毫秒。
- 本机 150% 的 clock-35 用时 147.84 秒，6 项通过 5 项。隐私测试通过，包括真实空闲一分钟自动锁。双账号收图失败。[保存按钮现场](screenshots/round-35/hover.webp)。j35-verify 和 j35-trace 分别在 29.90 和 27.04 秒重现，鼠标仍指向前一条消息。逐帧测得窗口激活前后消息区高度从 489 变到 530，第一帧按钮顶部在 521，移动鼠标时是 516.144，下一帧 557.144，最终 553。通知抢占了一行，恰好抵消新消息的少量上浮，导致点击目标跳走。
- [原短通知](screenshots/round-35/pushed.webp) · [原长通知](screenshots/round-35/pushed-long.webp) · [新短通知](screenshots/round-35/floating.webp) · [新长通知](screenshots/round-35/pinned.webp) · [返回](screenshots/round-35/back.webp) · [收图悬停](screenshots/round-35/picture.webp)。修改 Chat.qml，把聊天通知放在标题栏的单行空位，长消息省略，验证错误和长操作反馈仍单独显示。原来的通知隐私选项和锁定检查保留。两种通知出现、消失时都校验最后一张图片和消息区的精确位置。双账号测试在同一次悬停后还要确认原点击位置仍然属于保存图标。没有等待动画结束才取点。
- banner-pre 3 项通过，6.175 秒。加入位置检查后 35a、35b 各 2 项通过、1 项失败，18.09 和 19.09 秒。通知是否缩短的判断与看图控件重名，长错误也被省略。改用明确的属性名。35c 3 项通过，6.319 秒。对照通知渐显的 0、47、93、139 毫秒与完整错误的四帧。激活窗口时通知立即消失，10c-return 只记录一张静止画面。
- walk-35 在 100% 下通过，39.09 秒，切换 24 次空白 0 次。150% 不录图的 fast-35 在 27.37 秒失败，check-35 仍是 5/6，142.02 秒。j35-trace2、j35-start 又在 27.17、32.12 秒失败。此时消息区已稳定为 530。按钮先收到悬停进入，随后系统补发窗口进入事件，取消了模拟的悬停。j35-rest 在消息完全出现时测试能稳定指向图标，后续却在群重发菜单处失败，用时 39.14 秒。保留原测试的第一个取点。准备好以后检查横坐标不变，竖向只允许原本 9 像素的上浮，再向原始位置投递悬停和点击。
- 临时诊断首次编译遇到同名变量 action，已改名。j35-menu2 记录到重发项和回复项都在纵坐标 589，菜单高 12，未触发重发，43.76 秒失败。关动画时 opened 只表示过渡已结束。第一次实际绘制后菜单高 165，重发项在 585，各项均已分离。j35-menu3 在 26.31 秒通过。增加首次绘制即检查各项互不重叠、只触发一次和确认前无新增消息的断言。
- j35-real 在 150% 下通过，26.63 秒，12 条消息到达共 960 毫秒。walk-35b 在 100% 下通过，34.45 秒。[菜单第一帧](screenshots/round-35/menu.webp)与稳定帧的文件散列相同。[确认时仍为三条](screenshots/round-35/resend.webp) · [新消息保留独立状态](screenshots/round-35/resent.webp)。
- pass-35 重新构建后按原超时串行，启动、桌面、隐私、退出、双账号和面板 6/6 通过，153.71 秒。双账号 26.71 秒，24 次切换无空白。详见[窗口测试依据](references.md)。
- 自评 15/14/10/10/10/9/10/5/5/9，合计 97。收图操作和空闲恢复已稳定，保留低功耗及其他设备的复验项。下一步减少私聊详情的重复说明，检查清空草稿时发送键过渡和空状态。

## 36 · 把消息详情变成一句能读懂的状态

[已读，原版](screenshots/round-36/old.webp) · [改后](screenshots/round-36/after.webp) · [失败，原版](screenshots/round-36/old-failure.webp) · [改后](screenshots/round-36/failure.webp) · [群消息，原版](screenshots/round-36/old-group.webp) · [改后](screenshots/round-36/group.webp) · [文件消息](screenshots/round-36/file.webp) · [动画中段](screenshots/round-36/half.webp)

- round-36pre 同一条消息分别进入八种状态。发送中、失败、过期都会写两次，未知和已发送在详情里看起来一样。已读的两行都写了时间未提供。8 种图都看过，4 项通过，9.100 秒。清空输入的第一帧仍有发送色块。
- 修改 Chat.qml、MessageStatus.qml、Tool.qml 和 tests/visual.cpp。私聊详情从宽 394 减到 346，有发送时刻才显示数值。把已送达和已读放到一行，缺少的时刻一起说明。未知、过期、失败和设备失效各用独立图标，只有一处提示。群里统一写“尚未确认送达”，保留每位适用成员的重试图标和文字提示。文件消息单列无法确认下载的事实。重新初始化合成联系人，长列表、换行和状态样例同步最后一条预览。
- [原空白首帧](screenshots/round-36/old-send.webp) · [第一次试改](screenshots/round-36/first.webp) · [改后首帧](screenshots/round-36/send.webp) · [状态一览](screenshots/round-36/status.webp)。36a 为 3 项通过、1 项失败，9.513 秒。36b 加诊断，2 通过、1 失败，1.535 秒。发送已禁用但保留白图标、实心绿和 100% 不透明度。改为直接切换可用颜色，仅恢复可用时渐显。验证空输入、空白行和短时间输入再删除后的颜色与透明度。36c 为 4 项通过，9.677 秒。私聊详情 0、82、138、215 毫秒，群详情 0、63、147、205 毫秒。灰勾和蓝勾都能分开认清，没有补写没有来源的时间。
- 36d 在 150% 显卡绘制下 9 项通过，38.744 秒。16 次长列表切换没有旧行或末行缺失。随后冒烟 2/3，106.08 秒。旧桌面测试限时 60 秒，CTest 记录超时 63.57 秒。tests/desktop.cpp 和 src/network/CMakeLists.txt 补充时间标记与持久化测试日志。diag-36 仍超时 62.14 秒，完成窄窗时只用了 5.238 秒。旧模式不支持附件，原来不可见的重试键仍读附件属性，有 3 条警告。改为先判断支持的客户端类型。diag-36e 通过 9.04 秒，离线和重名登录阶段用时 2.306 秒，无警告。
- mark-36a、b、c 均在 60 秒以内通过，10.73、8.55、10.06 秒，未再观察到警告。临时测量窗口线程超过 150 毫秒的单次事件。desk-plain 用时 8.13 秒，其中连接事件 1266 毫秒，光标事件 844 毫秒。旧模式没有应用锁，按正式客户端的 500 毫秒精确定时周期临时对比，desk-tick 和 desk-clock 分别 6.26、7.21 秒，均没有这类慢事件。移除后 desk-reset 用时 6.74 秒，连接事件 450、156 毫秒。已移除临时事件跟踪。旧模式桌面测试保留 500 毫秒界面响应采样、分段时间及独立日志。可选截图改为按帧稳定判定。没有修改网络和证书处理，无法把两次超时完全归因于定时器。
- smoke-36 重新构建，启动、桌面、面板 3/3，合计 43.87 秒。桌面 8.28 秒，采样 11 次，实际最长间隔 887 毫秒，包含建窗和联网。这个数值不能当成每帧渲染耗时。
- 自评 15/15/10/10/10/8/10/5/5/9，合计 97。[标题栏灰闪](screenshots/round-36/dim.webp) · [蓝色时钟](screenshots/round-36/clock.webp)。慢放发现标题悬停结束时中间帧闪灰，快速改变合成消息状态时图标短暂沿用旧色。下一轮对照修正。

## 37 · 让悬停淡出和消息图标准确变色

[原 48 毫秒](screenshots/round-36/dim.webp) · [新 47 毫秒](screenshots/round-37/after.webp) · [鼠标指向标题](screenshots/round-37/hover.webp) · [已读悬停](screenshots/round-37/receipt.webp)

- 同一个背景色淡到透明黑色，过渡中间的大块灰色比移入时更重。Chat.qml、Tool.qml、Entry.qml、Selector.qml 和 Preferences.qml 在透明时保留底色。菜单、成员、标题、图标、输入框和下拉项统一修正。
- [原时钟](screenshots/round-36/clock.webp) · [灰色时钟](screenshots/round-37/clock.webp) · [原问号](screenshots/round-37/old-question.webp) · [等待确认](screenshots/round-37/question.webp) · [原失效](screenshots/round-37/old-invalid.webp) · [设备已换](screenshots/round-37/invalid.webp)。MessageStatus.qml 仅在进入已读时渐变到蓝色。消息从一种状态变到另一种时，已读以外立即使用正确颜色，避免误认。没有调整收发判断和状态来源。
- tests/visual.cpp 同时检查标题悬停、透明时底色的红绿蓝分量、快速变化后图标的即时颜色和已读最终颜色。37a 的 6 项过了 5 项，23.792 秒，在标题悬停与颜色的组合判断失败。此前在发出鼠标事件后才等窗口布局稳定。先抓取原有的完整首帧，再按已排好位置的标题中心投递鼠标，分开验证两个条件。37e 在 7.741 秒内通过 3 项。看过 0、47、70 和 281 毫秒的标题画面，私聊详情取 0、84、136、213 毫秒，深色群聊取 0、63、126、181 毫秒。灰块消失，状态说明和图标一致。
- 37b 测了菜单、导航与上翻历史，5 项通过，22.534 秒。业务冒烟 3/3，58.17 秒。[灰勾](screenshots/round-37/read-start.webp)到[蓝勾](screenshots/round-37/read-end.webp)共 7 个不同帧。放大核对了第 0、60、111 和 158 毫秒。看过文件悬停、消息菜单、图片打开和[进度条](screenshots/round-37/upload.webp)的连续帧。
- proof-37 用本机 150% 缩放、不录屏再次串行验证。视觉、退出与隐私、文件、双账号 4/4，82.05 秒。双账号在 661 毫秒里切换 24 次，未发现空白。
- 自评 15/15/10/10/10/9/10/5/5/9，合计 98。保留两分用于其他显卡和辅助技术的实际体验。下一步分两次完整复查，先看日常界面、收发与动画，再看全部窗口尺寸、缩放和主题。

## 38 · 两人群里也看得清每个人

[双账号发现遮挡](screenshots/round-38/before.webp) · [改后双账号](screenshots/round-38/after.webp) · [固定组原版](screenshots/round-38/old.webp) · [改后](screenshots/round-38/new.webp)

- 第 37 轮后的第一次综合复查发现了新问题。qa-b1、b2、b3、b4 在 100% 下分别通过 5、5、10、7 项，34.478、22.325、18.232、17.957 秒。看过前 3 组的 146 张软件绘制画面和第 4 组的 16 张显卡绘制画面。选取 32 组操作的开头、两张中间帧和结束帧核对。检查了菜单、页面、头像、输入、看图、弹层、资料、搜索、发送、回执和异常退出。qa-live 在 100% 下检查颜色的 3 项通过，1.228 秒，150% 的启动、桌面和面板 3/3，56.53 秒。看过 33 张临时账号窗口截图。
- walk-final 在本机运行两端，40.15 秒通过，24 次切换 763 毫秒，空白 0 次，12 条连续消息全部到达用时 912 毫秒。检查 66 张画面时放大看了重新登录的未读群。两人群的后一个圆压住前一个人的第二个字，标题、会话行与资料里的人名也会因头像尺寸而显示不同字数。固定四人群并没有暴露这个问题。
- [原资料栏](screenshots/round-38/old-drawer.webp) · [现资料栏](screenshots/round-38/drawer.webp) · [原三人](screenshots/round-38/old-three.webp) · [现三人](screenshots/round-38/three.webp)。mosaic-old 3 项通过，2.482 秒。第一次试改 mosaic-fit 不能给只读属性赋值，初始化失败，1 通过、1 失败，0.080 秒。Avatar.qml 允许组合头像指定单字，其余头像仍按宽度判断。GroupAvatar.qml 把双人、三人直径从整体的 71%、57% 改为 61%、54%，保留四角拼图。mosaic-fit2 的 3 项通过，2.712 秒。
- tests/visual.cpp 的 mosaics 与 CMakeLists.txt 在原 90 秒内增加检查。验证 2、3、4、6、2 人动态变化，名单、标题、侧栏的子项数量和边界，圆心间距足以保留每个小圆中间六成宽度给文字。确认[本机个人头像](screenshots/round-38/portrait.webp)、[自选群图](screenshots/round-38/custom.webp)及清除后的恢复。38a 通过 5 项，3.623 秒，启动、桌面和面板 3/3，43.43 秒。
- round-38-100 到 200 在 5 档缩放各通过 3 项，依次 4.767、5.010、5.525、5.794、6.200 秒。比较了 20 处头像局部，[六人群在 200% 下](screenshots/round-38/large.webp)仍有间隔。资料栏出现有 9 至 10 个不同帧，主题改变有 8 个。看过 150% 的 0、[148](screenshots/round-38/film.webp)、196、276 毫秒，以及切换主题的 0、54、134、193 毫秒。walk-38 四项通过，84.48 秒，24 次切换无空白，12 条消息全部到达用时 803 毫秒。对照两端打开群成员和重登时的画面。双账号每次重新注册，标识不同，颜色和次序可能改变。固定组使用完全相同的标识做尺寸对照。
- 自评 15/15/10/10/10/9/10/5/5/9，合计 98。可见遮挡已排除，独立进程的长列表数据见[性能实测](performance.md)。继续做两次独立的全局检查，并核对视频采样时长。

## 39 · 点开关文字就能操作，设置按栏目加载

[原来经过文字](screenshots/round-39/old.webp) · [现在经过文字](screenshots/round-39/hover.webp) · [点击原位置](screenshots/round-39/before-click.webp) · [现在点击](screenshots/round-39/click.webp) · [原方向键](screenshots/round-39/before-key.webp) · [现在按右方向键](screenshots/round-39/arrow.webp) · [开关焦点](screenshots/round-39/focus.webp)

- 第三个完整候选通过后单独启动解压包，发现首次打开就创建了设置的所有栏目。用相同的临时资料在 1280×720 复查。旧画面里鼠标指到“深色主题”没有反馈，点文字也没反应。按右方向键仍选中“随笔”。measure-old-controls 的显卡和软件绘制各执行 3 项，1.719 和 1.561 秒。原检查记录是否切换，不要求旧程序通过新操作。
- 修改 Preferences.qml、Toggle.qml、CMakeLists.txt 和 tests/visual.cpp。只创建正在使用的设置内容。外观开关整行可用，悬停浅色填充，键盘有轮廓。离开一栏不丢偏好，也不保留已显示的设备编号。通知和锁定下拉框打开时断线，检查同步收到且仅收到一次关闭信号。[断线第一帧](screenshots/round-39/lost.webp)已无菜单。
- round-39a 共 5 通过、1 失败，42.618 秒。按 Tab 跳过了“减少动画”。给设置导航和开关明确键盘焦点规则后，39b 通过 5 项，6.115 秒，启动、桌面、面板 3/3，46.69 秒。让四张背景只占一个 Tab 停靠点时，39c 仍为 5 通过、1 失败，26.476 秒。当前项还没交出焦点就取消键盘入口，出现三次 Qt 警告，Tab 无法离开。修正交接顺序并让这条警告直接判为失败。39d 通过 6 项，27.781 秒，另有 3/3，46.14 秒。
- 慢放发现[切到夜间时的亮边](screenshots/round-39/before-edge.webp)。把动画限制在悬停强度的变化上，主题色当场生效。39e 通过 6 项，29.486 秒，另有 3/3，56.56 秒。检查切换前和两次切换当下的边框颜色。复看[第 0 毫秒](screenshots/round-39/first.webp)、26、[85](screenshots/round-39/mid.webp)、183 毫秒，未选壁纸不再闪白，滑块平滑到右端。核对悬停、方向键、关闭通知和锁定菜单的连续帧。
- round-39-100 到 200 各 3/3，用时 4.099、4.539、4.749、5.083、5.575 秒。软件绘制与附件、头像合测 5/5，7.232 秒。逐档看过[窄窗](screenshots/round-39/narrow.webp)和[200% 原图](screenshots/round-39/large.webp)。Tab 落到选中的背景，方向键从第一张能回到最后一张，禁用时跳过“减少动画”。首屏内存和打开耗时的取舍见[按栏目测量](performance.md)。
- 自评 15/15/10/10/10/9/10/5/5/9，合计 98。开关和壁纸反馈改善，不给已达上限的控件项额外加分。首帧时间仍有波动，读屏与多显示器需要人工核对。接下来按新的代码再做两组独立复查，并对最后的解压包复测内存。

## 40 · 连续保存文件时，另一个按钮留在原位

[原来下载中](screenshots/round-40/before.webp) · [现在下载中](screenshots/round-40/after.webp) · [原来移到第二个文件](screenshots/round-40/old-next.webp) · [现在移到第二个文件](screenshots/round-40/next.webp)

- 第四次完整回归里，第一份文件保存成功，紧接着点另一份文件时，鼠标落点已经不在原按钮内。之前拍摄每个步骤都会等界面稳定，漏掉了这个短暂变化。保留 tests/journey.cpp 的点击次序、坐标和断言，在位置改变时多输出一次几何数据。
- 在 tests/visual.cpp 重建两份 16 字节文本文件的场景。用 CMakeLists.txt 加入现有 ui_files，时限仍为 90 秒。窗口 1024×680，软件绘制，150%。round-40-origin 通过 2 项、失败 1 项，3.169 秒。86 次采样中，消息区高度从 530 变成 486 再回到 530。保存图标中心纵坐标从 513.5 到 469.5 又回到 513.5。位移 44，比 37 高的按钮还大。
- Chat.qml 把上传和下载进度放进聊天标题栏。A 版把文字和[短进度条](screenshots/round-40/short.webp)放在一起，4/4，6.963 秒，85 次采样无位移。加测 700×520 深色群聊，40a-edge 通过 2 项、失败 1 项，3.170 秒。[通知占用了进度条的位置](screenshots/round-40/lost.webp)。B 版改用标题栏下沿，4/4，7.411 秒，86 次无位移。看图发现[通知旁的叉号](screenshots/round-40/cross.webp)容易被理解为关闭通知，实际会取消传输。
- Glyph.qml 增加圆圈内的方形停止符号。C 版显卡绘制 100%，6/6，19.612 秒，启动、桌面、面板 3/3，47.12 秒。检查按钮位置 34 次无位移。开启减少动画时，[原来的静止长条](screenshots/round-40/full.webp)像已经完成，回到[空会话时](screenshots/round-40/touch.webp)贴住底边。
- D 版在[文件检查](screenshots/round-40/bar.webp)期间改用居中的静态短线，正常动画用[移动短线](screenshots/round-40/moving.webp)。检查 0、252、500、718 毫秒的位置。还核对了[通知](screenshots/round-40/notice.webp)、[未选会话](screenshots/round-40/away.webp)及[中断与重试](screenshots/round-40/retry.webp)。上传 0、28、73、121 毫秒，保存后 0、48、103、162 毫秒都没看到列表跳动。round-40d 显卡 150% 通过 6/6，22.756 秒，启动、桌面、面板 3/3，41.42 秒。
- 同一软件绘制条件下，round-40-software 共 3/3，4.441 秒，84 次采样位移为 0。显卡绘制 round-40-100、125、150、175 和 [200%](screenshots/round-40/large.webp) 各 3/3，5.289、5.549、5.992、6.338、6.942 秒。记录 34、32、33、33、30 次，列表始终高 530，保存按钮中心始终在 (400.5, 513.5)。另在不拍摄的情况下以 100%、200% 真实双端收发，plain-40-100 和 plain-40-200 各 1/1，用例 32.25、27.65 秒。
- dry-40 用本机 150% 串行跑七项，7/7，125.75 秒。启动 0.61、桌面 6.17、视觉 45.30、退出与隐私 7.73、文件与头像 6.65、双端 26.47、面板 32.51 秒。24 次切换 701 毫秒，0 次空白。12 条输入 838 毫秒，全部收到 975 毫秒。检查五档的 20 张画面及同条件前后截图。原来鼠标停在消息上方，改完后同一操作能看到下载图标和保存提示。
- 自评 15/15/10/10/10/9/10/5/5/9，合计 98。按钮位置和窄窗反馈改善，滚动与辅助功能仍按同一标准扣分。下一步检查换到另一位联系人时，用户能否分辨是哪条聊天在传输。

## 41 · 换了聊天也能认出原来的传输

[原来切到私聊](screenshots/round-41/before.webp) · [改后切到私聊](screenshots/round-41/after.webp) · [原来切到群聊](screenshots/round-41/old-dark.webp) · [改后切到群聊](screenshots/round-41/dark.webp) · [原来传输中断](screenshots/round-41/old-retry.webp) · [现在中断](screenshots/round-41/retry.webp)

- round-41-before 为 150% 显卡绘制，3/3，4.816 秒。固定群聊上传 63% 时打开私聊，或私聊下载 97% 时打开群聊，标题和传输中断提示都看不出文件属于哪个聊天。界面容易让人误以为收件人也变了。此时测试只记录旧版行为。
- panel.h、panel.cpp 在开始准备文件时记住会话，只向界面提供是否属于其他聊天，并将进度复位为未知。原有收件人、成员版本、文件核验与重试逻辑未变。Chat.qml 在[原会话](screenshots/round-41/group.webp)仍只写进度，换到别处才多一行“其他聊天”，不带出姓名或文件名。[切回原群](screenshots/round-41/back.webp)不保留额外提示。重试也能区分来源。
- tests/visual.cpp 与 CMakeLists.txt 新增 elsewhere，检查切换前后、停止按钮、通知和进度条的边界。tests/panel.cpp 在真实发送和保存入口检查准备状态。[原来的测试正文](screenshots/round-41/old-example.webp)说消息正在服务器排队，和过期图标并列时容易误认为是系统说明。保留 18 个汉字及标点的长度，换成[周末看日落的邀约](screenshots/round-41/example.webp)，重登额外核对原消息与重发正文。两次注册用不同临时账号，头像颜色和时刻可能不同。
- 41a 的 5 项界面检查和 3 项启动、桌面及面板测试分别用时 15.998、41.89 秒，全部通过。对照跨聊天上传的 0、[111](screenshots/round-41/fade.webp)、171、249 毫秒和下载的 0、51、120、202 毫秒，换页当帧就能看到“其他聊天”。在[窄窗同时收到通知](screenshots/round-41/notice.webp)时文字位置有限，为停止按钮补上[当前步骤提示](screenshots/round-41/hint.webp)。41b 界面 6/6，24.867 秒，启动、桌面、面板 3/3，46.29 秒。
- 150% 软件绘制 4/4，11.330 秒。显卡 100%、[125%](screenshots/round-41/light.webp)、150%、175%、[200%](screenshots/round-41/large.webp) 各 4/4，13.655、14.410、14.969、16.024、15.800 秒。保存按钮累计 87 加 156 次采样，最大位移 0。
- dry-41 七项 7/7，141.91 秒。切换 24 次没有空白，连续 12 条全部收到。看过各档的进度、重试、检查与提示，还对照 41b 的 0、62、146、225 毫秒回到原群的画面，悬停 514 毫秒可见完整文字。没有给原联系人增加额外确认。
- 自评 15/15/10/10/10/9/10/5/5/9，合计 98。补足了传输来源与进度的表达，不增加正常聊天的负担。真实多屏与读屏仍需独立验证。接下来用最新代码分两次检查其他页面、业务和各种窗口尺寸。
