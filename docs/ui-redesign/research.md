# 从桌面聊天工具学到什么

调研日期为 2026-12-24。查阅上游源码、项目说明和官方展示。没有访问第三方个人聊天，没有把上游素材放入产品。外部演示所处的版本与本轮运行的 CipherChat 各自独立。

| 观察对象 | 实际看到了什么 | CipherChat 的取舍 |
|---|---|---|
| [Telegram Desktop 官方截图与交互录像](https://telegram.org/blog/desktop-1-0) | 早期桌面示例的名字和时间同一行，发言人与摘要同一行。选中态贯穿整行。附件有清晰图形，时间利用正文末尾的空位。录像中看了编辑姓名、三点菜单弹出及退出、侧栏悬停。 | 列表保持一条阅读轴。视觉强调留给标题和选中者。常用动作可见，低频动作收进菜单。前景和遮罩分开过渡，不照搬旧版布局。 |
| [会话样式](https://github.com/telegramdesktop/tdesktop/blob/dev/Telegram/SourceFiles/dialogs/dialogs.style) | 默认行高 62、头像 46、名字和预览都从横坐标 68 开始，时间和未读单列参数。 | 按中文字体和可用宽度重新选尺寸。右边给状态留出位置，避免悬停时顶掉文字。 |
| [Telegram 消息绘制](https://github.com/telegramdesktop/tdesktop/blob/dev/Telegram/SourceFiles/history/view/history_view_message.cpp) 与 [上下文菜单](https://github.com/telegramdesktop/tdesktop/blob/dev/Telegram/SourceFiles/history/view/history_view_context_menu.cpp) | 角落、尾部、正文下方的信息分别处理。菜单跟随消息类型。 | 连发时改变朝向头像一侧的圆角。长文本、文件和短句用不同的时间排列，保留异常原因。 |
| [Desktop App Toolkit 菜单](https://github.com/desktop-app/lib_ui/blob/master/ui/widgets/popup_menu.cpp) 及 [控件样式](https://github.com/desktop-app/lib_ui/blob/master/ui/widgets/widgets.style) | 按屏幕可用区域约束位置，处理 Esc，阴影、内边距及进入退出时长各自配置。 | 使用 Qt Quick 窗口内弹层，给边缘留余量。键盘和鼠标共用动作。 |
| [Signal Desktop 消息](https://github.com/signalapp/Signal-Desktop/blob/main/ts/components/conversation/Message.dom.tsx) 与 [外观说明](https://support.signal.org/hc/en-us/articles/360007320951-Chat-Colors-Wallpaper-and-Themes) | 上下连续状态可独立决定。正文、状态与占位组件分开，附件也考虑上下折叠。 | 用真实发送者标识判断相邻性。收发状态独立于文件保存状态，用户正文始终按纯文本处理。 |
| [Telegram 主题说明](https://core.telegram.org/themes) 与 [主题示例](https://telegram.org/blog/chat-themes-interactive-emoji-read-receipts) | 背景可选，日夜版分别考虑。 | 固定图案与滚动列表分层，使用安静的明暗两套色阶，提供纯色选项。 |
| [WhatsApp Windows 官方展示](https://about.fb.com/news/2023/03/faster-speeds-improved-calling-whatsapp-desktop/) | Windows 版本强调桌面操作与熟悉的聊天结构。 | 保存、打开文件继续走系统选择器。没有实现的语音、视频和通话不放入口。 |

## 评审方法

同一台机器保持窗口大小、主题、账号、时间和消息集合不变，对比同一位置的变化。先看未读、头像和文字是否能迅速分辨，再看操作反馈和紧凑窗口。真实收发测试使用另一组临时账号，核验服务器、认证回执、文件和应用锁。画面丰富度不能代替这些功能验证。
