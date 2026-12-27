#include "privacy.h"
#include <QBuffer>
#include <QFile>
#ifndef CIPHERCHAT_NATIVE
#include <QImageReader>
#else
#include "raster.h"
#endif
#include <ZXing/BitMatrix.h>
#include <ZXing/MultiFormatWriter.h>
#include <ZXing/ReadBarcode.h>

QByteArray Privacy::code(const QByteArray &data) {
    if (data.isEmpty() || data.size()>128) return {};
    try {
        const auto text=QByteArray("CC1:")+data.toBase64();
        auto bits=ZXing::MultiFormatWriter(ZXing::BarcodeFormat::QRCode)
            .setMargin(4).encode(text.toStdString(),288,288);
#ifndef CIPHERCHAT_NATIVE
        QImage image(bits.width(),bits.height(),QImage::Format_Grayscale8);
        if (image.isNull()) return {};
        for (int y=0;y<image.height();++y)
            for (int x=0;x<image.width();++x) image.scanLine(y)[x]=bits.get(x,y) ? 0 : 255;
        QBuffer out;
        if (out.open(QIODevice::WriteOnly) && image.save(&out,"PNG")) return out.data();
#else
        if (bits.width()!=288 || bits.height()!=288) return {};
        QByteArray pixels(288*288,Qt::Uninitialized);
        for (int y=0;y<288;++y)
            for (int x=0;x<288;++x) pixels[y*288+x]=bits.get(x,y) ? 0 : char(255);
        return Raster::convert(Raster::Encode,pixels,288,288);
#endif
    } catch (...) {}
    return {};
}

QByteArray Privacy::decode(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size()>4*1024*1024) return {};
    const auto head=file.peek(8);
    const bool png=head==QByteArray::fromHex("89504e470d0a1a0a");
    if (!png && !head.startsWith(QByteArray::fromHex("ffd8ff"))) return {};
#ifndef CIPHERCHAT_NATIVE
    QImageReader reader(&file,png ? "png" : "jpeg");
    reader.setAutoDetectImageFormat(false);
    const auto size=reader.size();
    if (size.isEmpty() || size.width()>2048 || size.height()>2048) return {};
    try {
        const auto image=reader.read().convertToFormat(QImage::Format_Grayscale8);
        if (image.isNull()) return {};
        ZXing::ImageView view(image.constBits(),image.width(),image.height(),ZXing::ImageFormat::Lum,int(image.bytesPerLine()));
#else
    try {
        const auto gray=Raster::convert(Raster::Scan,file.read(4*1024*1024+1));
        if (gray.size()<9) return {};
        const auto width=qFromBigEndian<quint32>(gray.constData()),height=qFromBigEndian<quint32>(gray.constData()+4);
        if (!width || width>2048 || !height || height>2048 || gray.size()!=8+width*height) return {};
        ZXing::ImageView view(reinterpret_cast<const uint8_t *>(gray.constData()+8),int(width),int(height),ZXing::ImageFormat::Lum);
#endif
        auto results=ZXing::ReadBarcodes(view,ZXing::ReaderOptions().setFormats(ZXing::BarcodeFormat::QRCode));
        if (results.size()!=1 || !results.front().isValid()) return {};
        const auto raw=QByteArray::fromStdString(results.front().text());
        if (!raw.startsWith("CC1:") || raw.size()>176) return {};
        const auto bytes=QByteArray::fromBase64(raw.mid(4),QByteArray::AbortOnBase64DecodingErrors);
        if (bytes.size()<=128 && bytes.toBase64()==raw.mid(4)) return bytes;
    } catch (...) {}
    return {};
}
