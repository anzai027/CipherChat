#pragma once
#include <QByteArray>
#include <QSize>
#include <QtEndian>

namespace Raster {
// 只在系统解码器中解码，输入大小和像素上限仍由两边检查。
enum Task { Thumbnail, Portrait, Scan, Encode, Check };
QByteArray convert(Task task,const QByteArray &data,int width=0,int height=0);
inline QSize size(const QByteArray &png) {
    if (png.size()<33 || !png.startsWith(QByteArray::fromHex("89504e470d0a1a0a0000000d49484452"))) return {};
    const auto w=qFromBigEndian<quint32>(png.constData()+16), h=qFromBigEndian<quint32>(png.constData()+20);
    return w>0 && h>0 && w<=4096 && h<=4096 && quint64(w)*h<=4194304 ? QSize(int(w),int(h)) : QSize{};
}
}
