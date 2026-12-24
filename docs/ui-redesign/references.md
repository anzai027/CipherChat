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

## 缩放与可读性

- 采用 [Qt 6 的高分屏测试方法](https://doc.qt.io/qt-6/highdpi.html#testing)，按系统原比例计算 QT_SCALE_FACTOR。比较实际窗口尺寸、设备像素比和抓帧像素数。大于显示器的测试单独标记。
- 色彩计算参考万维网联盟的[文字对比度](https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html)与[非文字对比度](https://www.w3.org/WAI/WCAG22/Understanding/non-text-contrast.html)。对常用文字和底色组合按 4.5 比 1 检查，图标配色也采用该值作为内部目标。只覆盖列出的主题色和合成背景，未对整个桌面环境进行无障碍认证。
- Brand.qml 按本项目的 B.svg 路径绘制，沿用原色和圆角。窗口资源仍为原来的 brand.ico 与 brand.png。
- 软件后端按 [Qt 的局部重绘说明](https://doc.qt.io/qt-6/qtquick-visualcanvas-adaptations-software.html)、[图层坐标设置](https://doc.qt.io/qt-6/qml-qtquick-item.html#layer.textureMirroring-prop)和 [QSGSoftwareLayer 代码](https://codebrowser.dev/qt6/qtdeclarative/src/quick/scenegraph/adaptations/software/qsgsoftwarelayer.cpp.html)排查。没有移植 Qt 源码。在本机 6.12.1 上以实际渲染方向为准，同时检查尺寸和方向。

## 矢量壁纸

- 用 [Qt Quick 图片提供器](https://doc.qt.io/qt-6/qquickimageprovider.html)和[引擎注册](https://doc.qt.io/qt-6/qqmlengine.html#addImageProvider)在本机内存中交换图片。考虑到 [Image 的缓存和加载规则](https://doc.qt.io/qt-6/qml-qtquick-image.html)及 [QCache 对共享数据的处理](https://doc.qt.io/qt-6/qcache.html)，分别缓存缩略图与墙纸。项目自绘路径，没有下载纹样。

## 搜索与列表换页

- 参考 [Qt Shortcut](https://doc.qt.io/qt-6/qml-qtquick-shortcut.html) 和 [ListView 的键盘选择、定位与复用接口](https://doc.qt.io/qt-6/qml-qtquick-listview.html)。姓名、时间、文件名都由已有本机记录和联系人信息提供。
- 根据 [Qt 6.12.1 的视图实现](https://github.com/qt/qtdeclarative/blob/v6.12.1/src/quick/items/qquickitemview.cpp) 与[代理模型实现](https://github.com/qt/qtdeclarative/blob/v6.12.1/src/qmlmodels/qqmldelegatemodel.cpp)排查视图尚有异步请求时重置数据的警告。用 [Qt Test 的警告断言](https://doc.qt.io/qt-6/qtest.html#failOnWarning)复验。使用公开接口，没有复制 Qt 代码或新增 Qt 模块。

## 键盘、动画和刷新

- 参考 [Qt Popup 的关闭流程](https://doc.qt.io/qt-6/qml-qtquick-controls-popup.html)和 [6.12.1 的焦点恢复实现](https://github.com/qt/qtdeclarative/blob/v6.12.1/src/quicktemplates/qquickpopup.cpp)，在回复菜单关闭后再把输入焦点交回正文。未修改 Qt 控件源码。
- Windows 通过 [SystemParametersInfoW 的 SPI_GETCLIENTAREAANIMATION](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-systemparametersinfow) 只读查询动画偏好。客户端在窗口创建和[应用重新获得焦点](https://doc.qt.io/qt-6/qguiapplication.html#applicationStateChanged)时检查，沿用已有的 [QML 上下文](https://doc.qt.io/qt-6/qqmlcontext.html)。仅在系统值变化时更新，不向系统写设置。
- 依据 [QString 的 UTF-16 字面量说明](https://doc.qt.io/qt-6/qstring.html)，将刷新热路径里的固定字段名在编译时构造。性能数据按同机 Release 构建实测。
- 连接表单用 [QHostAddress::setAddress](https://doc.qt.io/qt-6/qhostaddress.html#setAddress) 识别第六版互联网地址（IPv6），用 [TextInput](https://doc.qt.io/qt-6/qml-qtquick-textinput.html) 的输入和回车事件切换焦点。纯本地拆分，证书选择、信任和连接仍用原有流程。
- 参照 [Qt Quick Dialog 的 accept、done 和 close 的区别](https://doc.qt.io/qt-6/qml-qtquick-controls-dialog.html#done-method)，仅在明确接受后重新发送，Esc 关闭和点击空白不发送。
- 依据 [Qt 6.12.1 的显示刷新服务](https://github.com/qt/qtbase/blob/v6.12.1/src/gui/rhi/qdxgivsyncservice.cpp#L90-L98)、[Windows 窗口更新](https://github.com/qt/qtbase/blob/v6.12.1/src/plugins/platforms/windows/qwindowswindow.cpp#L3812-L3857)和[平台计时器](https://github.com/qt/qtbase/blob/v6.12.1/src/gui/kernel/qplatformwindow.cpp#L730-L748)，对照测试刷新通知缺失。只在 Windows 的 Qt 6.12 系列、没有手工设置时，用 [qputenv](https://doc.qt.io/qt-6/qtenvironmentvariables.html#qputenv) 在应用启动之前选择计时请求。视觉夹具通过 [Qt Test 的 initMain](https://doc.qt.io/qt-6/qtest-overview.html) 走同一入口。该环境开关属实现细节，换 Qt 版本要重新验证。未链接 Qt 私有接口，未引入第三方代码。

## 已保存图片的预览

- 按 [Qt Quick 图片提供器](https://doc.qt.io/qt-6/qquickimageprovider.html)和 [QML 引擎的所有权约定](https://doc.qt.io/qt-6/qqmlengine.html#addImageProvider)，仅给当前窗口的引擎注册本地小图。小图使用数字索引，不包含路径或聊天标识。界面图片关闭引擎缓存，打开、缩放、关闭均使用同一张已解码小图。
- 依据 [QImageReader 的尺寸与格式检查](https://doc.qt.io/qt-6/qimagereader.html)和 [QHash 的删除接口](https://doc.qt.io/qt-6/qhash.html)，限制图片体积、尺寸和保留数量。接收方只使用原有附件流程校验并导出后的缩略图，不从远端加载用户资料。无新增依赖。
- 发件端会用 [QFileDevice](https://doc.qt.io/qt-6/qfiledevice.html) 检查文件大小和修改时间，并用 [QIODevice::seek](https://doc.qt.io/qt-6/qiodevice.html#seek) 在同一个已打开的文件上取本地缩略图。图片的 EXIF（相机保存的方向等信息）按 [QImageReader::setAutoTransform](https://doc.qt.io/qt-6/qimagereader.html#setAutoTransform) 和 [QImageIOHandler 的方向标记](https://doc.qt.io/qt-6/qimageiohandler.html#Transformation-enum) 处理。预览只在本机产生，不单独上传路径或缩略图。图片作为文件传输时保留原始内容及其元数据。

## 附件的文字测量

文件和图片的宽度来自 Qt Quick 的 [implicitWidth](https://doc.qt.io/qt-6/qml-qtquick-item.html#implicitWidth-prop)。只在附件上付出重新计算文本宽度的代价。长文件名保持原文，在可用区域内平衡行宽。用 [TextEdit.positionToRectangle](https://doc.qt.io/qt-6/qml-qtquick-textedit.html#positionToRectangle-method) 核对固定样例的点号和扩展名末尾是否在同一行。未引入排版库。

## 窗口与输入事件

[Qt Quick 6.12.1 的鼠标事件处理](https://raw.githubusercontent.com/qt/qtdeclarative/v6.12.1/src/quick/util/qquickdeliveryagent.cpp)会在渲染过程中重新判断悬停。用 [QTest 的鼠标事件](https://doc.qt.io/qt-6/qtest.html#mouseMove-1)模拟进入按钮，并在原坐标验证点击。查看 [Popup.opened 的定义](https://doc.qt.io/qt-6/qml-qtquick-controls-popup.html#opened-prop)与 [QQuickItem 布局时机](https://doc.qt.io/qt-6/qquickitem.html#ensurePolished)以区分菜单打开和内容排版完毕。另见[窗口空闲时的实测记录与计时器源码](performance.md)。只参考接口和行为，没有引入 Qt 私有头文件。

## 按需创建和键盘操作

对照本机 Qt 6.12.1 的 Basic/SwitchDelegate.qml、QtQuick/plugins.qmltypes 和 QQmlProperty 声明，并查阅 [Loader 的生存期和焦点](https://doc.qt.io/qt-6/qml-qtquick-loader.html)、[SwitchDelegate 的开关交互](https://doc.qt.io/qt-6/qml-qtquick-controls-switchdelegate.html)、[Item 的焦点策略](https://doc.qt.io/qt-6/qml-qtquick-item.html#focusPolicy-prop)和 [QQmlProperty 的读取接口](https://doc.qt.io/qt-6/qqmlproperty.html)。使用现有 Qt 组件，绘制和布局由项目实现。根据 [W3C 单选组的键盘操作建议](https://www.w3.org/WAI/ARIA/apg/patterns/radio/)设计壁纸选择，只参考操作习惯。未复制示例代码。沿用现有 Qt 授权条件。

本机内存采样参照微软的 [GetProcessMemoryInfo](https://learn.microsoft.com/en-us/windows/win32/api/psapi/nf-psapi-getprocessmemoryinfo) 和 [PROCESS_MEMORY_COUNTERS_EX2 字段定义](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex2)。只在 Windows 测试目录中比较工作集与专用提交量。未引入新的运行依赖。

## 连续保存附件

对照 [Qt Quick 布局尺寸规则](https://doc.qt.io/qt-6/qtquicklayouts-overview.html)、[每帧动画后的通知](https://doc.qt.io/qt-6/qquickwindow.html#afterAnimating)、[项目到窗口的坐标映射](https://doc.qt.io/qt-6/qquickitem.html#mapToScene)和 [Qt Test 鼠标移动事件](https://doc.qt.io/qt-6/qtest.html#mouseMove-1)，记录按钮在窗口中的位置和列表高度。停止传输的圆和方形路径在项目内绘制。未复制外部代码，没有增加图标包或运行库依赖。
