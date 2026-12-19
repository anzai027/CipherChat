# CipherChat 桌面评审 · 已选择 B · Windows 桌面布局，见 [实测记录](windows.md)

打开 index.html 切换三套布局、主题，右击气泡或点击标题。数据为合成示例，菜单动作、账号和发送未接后端。HTML 只用于评审，产品继续使用 Qt Quick。基线为 v1.0.0 的 src/network/Chat.qml、Theme.qml、Lock.qml 及 tests/panel.cpp。

## 上游调查

| 项目和具体文件 | 观察及取舍 | 依赖、许可、成本与复用 |
|---|---|---|
| [Telegram Desktop](https://github.com/telegramdesktop/tdesktop/blob/dev/Telegram/SourceFiles/history/view/history_view_context_menu.cpp) | 复制图片和取消下载分别注册动作。借鉴按对象及传输状态组织菜单 | C++、自有 UI 和消息模型，GPLv3，移植高。不复制 |
| [Kaidan](https://github.com/KDE/kaidan/blob/master/src/qml/ChatPage.qml) | 消息列表和 ChatPageSendingPane 分离，搜索后按消息编号定位高亮 | Kirigami 和应用模型，GPL-3.0-or-later，高。只借鉴分层 |
| [NeoChat](https://github.com/KDE/neochat/blob/master/src/timeline/MessageDelegate.qml) | 紧凑布局影响留白，头像开关与回复事件独立 | Kirigami、Addons、Matrix 模型，GPL-3.0-only，高。复用思路 |
| [FluentUI](https://github.com/zhuzichu520/FluentUI/blob/main/src/Qt6/imports/FluentUI/Controls/FluIconButton.qml) | Button.IconOnly 配悬停颜色及 FluTooltip | MIT，依赖 FluentUI 主题和图标体系，中。可依许可移植，建议保留 Qt Button |
| [Lucide](https://github.com/lucide-icons/lucide/tree/main/icons) | search.svg、reply.svg、check-check.svg 等。原型直接内联 SVG，以 CSS 统一尺寸和描边 | ISC 和部分 MIT，低。随附 Lucide-LICENSE.txt。当前 Qt SDK 未见 qsvg.dll，正式采用前验证部署或构建期导出多倍率位图 |
| [Qt ContextMenu](https://doc.qt.io/qt-6/qml-qtquick-controls-contextmenu.html) · [源码](https://github.com/qt/qtdeclarative/blob/v6.12.1/src/quicktemplates/qquickcontextmenu.cpp) | 附加类型延迟创建菜单，requested(position) 处理触发位置。优先 Menu、MenuItem 和键盘等价入口 | Qt Quick Controls，商业或 LGPLv3/GPL，低。可直接调用。ContextMenu 从 6.9 引入，当前实测 SDK 6.12.1，项目声明下限 6.8 需兼容处理 |

参考上游公开源码与项目展示资料，未在本机运行这些第三方客户端。没有复制其业务或控件实现。Lucide 下载自 main，实际使用版本以此提交内联内容为准。

## 操作迁移清单

| 类别 | 现有操作及拟定入口 |
|---|---|
| 高频 | 选择与搜索会话、标题头像与名称、在线状态、搜索记录、更多、输入、附件与发送。新建群收在列表头 |
| 上下文 | 文字回复、复制选区或正文；图片和文件下载或另存；投递详情、原密文重试、过期后主动新发分开。进度条仅在传输、失败或可取消时显示。引用取消与拖放错误就地显示。输入框按选区提供剪切复制粘贴全选 |
| 会话管理 | 私聊及群行置顶、静音、资料、清空本地记录。联系人搜索、请求、接受、拒绝、解除黑名单留在好友页。群邀请接受拒绝、邀请成员、编辑、同步、管理员变更、转让、移除、退出解散进群详情。按角色显示，危险动作二次确认。无单条删除接口时不显示该项 |
| 全局 | 注册、登录、恢复设备、断开及服务器配置留在账号页面。设置集中主题、动态效果、个人资料、保存、修改密码。历史向上加载，搜索框内继续搜索更早内容 |
| 安全 | 首次信任与身份变化保留阻断提示。资料栏进入安全号码、导入二维码和人工确认。移除好友、拉黑单列确认。安全中心保留状态刷新、通知、管理或关闭应用锁、立即锁定与解锁 |

正式实现时右击不改变文本选区，键盘菜单键、Shift+F10 和行内更多提供等价入口。菜单绑定稳定消息编号，展开及执行均复查权限。保留会话排序、锁定隐私和已读条件。页面操作盘点基于源代码，非所有拟定行为均已实现。
