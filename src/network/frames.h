#pragma once
#include <QtGlobal>
#include <QByteArrayView>

inline void configureFrames() {
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6,12,0) && QT_VERSION < QT_VERSION_CHECK(6,13,0)
    // 部分屏幕不再发出刷新通知，沿用 Qt 的窗口更新计时器。
    constexpr auto name="QT_D3D_NO_VBLANK_THREAD";
    if (!qEnvironmentVariableIsSet(name)) qputenv(name,"1");
#endif
}
