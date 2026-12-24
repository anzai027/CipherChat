# 参考与许可范围

以下为阅读位置。上游 dev、master、main 是会变化的分支，2026-12-24 查阅。没有引入这些聊天项目的库、图标、专属壁纸、截图、录像、字体文件或代码片段。

| 来源 | 许可与用途 |
|---|---|
| [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) · [LEGAL](https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL) | GPL-3.0-or-later，部分代码另有 OpenSSL 链接例外。只研究列表、气泡和菜单。 |
| [desktop-app/lib_ui](https://github.com/desktop-app/lib_ui) · [LEGAL](https://github.com/desktop-app/legal/blob/master/LEGAL) | GPL-3.0-or-later，部分代码另有 OpenSSL 链接例外。只研究控件分层与菜单。 |
| [Signal Desktop](https://github.com/signalapp/Signal-Desktop) · [消息文件许可](https://github.com/signalapp/Signal-Desktop/blob/main/ts/components/conversation/Message.dom.tsx) | 所查文件标注 AGPL-3.0-only。只研究布局方法。与项目既有 libsignal 依赖分开。 |
| [WhatsApp Windows](https://about.fb.com/news/2023/03/faster-speeds-improved-calling-whatsapp-desktop/) | 专有产品。只看公开展示，未取得其内部实现。 |
| [Lucide](https://github.com/lucide-icons/lucide) | 沿用原有内联路径和[许可原文](../ui-review/Lucide-LICENSE.txt)，ISC 及部分 MIT。无在线请求。 |
| [Qt 6](https://doc.qt.io/qt-6/) | 延用项目 Qt 动态链接部署和 [第三方声明](../../THIRD_PARTY_NOTICES.md)。本机 6.12.1，构建下限 6.9。系统字体由 Windows 提供，不随包复制。 |

查阅了 Qt 的 [列表与复用](https://doc.qt.io/qt-6/qml-qtquick-listview.html)、[四角半径](https://doc.qt.io/qt-6/qml-qtquick-rectangle.html)、[菜单](https://doc.qt.io/qt-6/qml-qtquick-controls-menu.html)、[弹层与过渡](https://doc.qt.io/qt-6/qml-qtquick-controls-popup.html#popup-transitions)、[连接错误分类](https://doc.qt.io/qt-6/qsslsocket.html#sslHandshakeErrors)、[输入法状态](https://doc.qt.io/qt-6/qml-qtquick-textedit.html)、[图片读取](https://doc.qt.io/qt-6/qimagereader.html)、[完整字符边界](https://doc.qt.io/qt-6/qtextboundaryfinder.html)、[软件渲染判断](https://doc.qt.io/qt-6/qml-qtquick-graphicsinfo.html)、[局部图层](https://doc.qt.io/qt-6/qml-qtquick-item.html#layer.enabled-prop) 和 [窗口抓帧](https://doc.qt.io/qt-6/qquickwindow.html)。直接使用现有 SDK 构建。

保留 [正式品牌 B](../brand/B.svg) 和原有应用标识。固定测试画面中的山湖插图由 tests/visual.cpp 用 Qt 绘制，属于合成数据，仅编进测试程序。
