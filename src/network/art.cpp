#include "art.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#ifndef CIPHERCHAT_NATIVE
#include <QImageReader>
#else
#include "raster.h"
#include <QFile>
#endif
#include <QJsonDocument>
#ifndef CIPHERCHAT_NATIVE
#include <QPainter>
#endif
#include <QRegularExpression>
#include <QTextBoundaryFinder>
#include "paths.h"

namespace {
const auto prefix = QStringLiteral("data:image/png;base64,");
constexpr int extent = 192;
constexpr int limit = 128 * 1024;

QStringList letters(const QString &text, int count) {
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme,text);
    QStringList result;
    for (int start=0; result.size()<count;) {
        const int end=finder.toNextBoundary();
        if (end<0) break;
        result.append(text.mid(start,end-start));
        start=end;
    }
    return result;
}

bool allowed(const QString &key) {
    static const QRegularExpression format("^[pg]/[a-zA-Z0-9_-]{1,64}$");
    return format.match(key).hasMatch();
}

// 文件只从本机选择，绝不把收到的头像字符当作路径。
QByteArray crop(const QUrl &source) {
    if (!source.isLocalFile() || !source.host().isEmpty()) return {};
    const auto path=source.toLocalFile();
    if (!Paths::portrait(path)) return {};
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink() || info.size()<=0 || info.size()>8*1024*1024) return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto bytes=file.read(8*1024*1024+1);
    if (bytes.size()!=info.size()) return {};
    const bool jpeg=bytes.startsWith("\xff\xd8\xff");
    if (!jpeg && !bytes.startsWith("\x89PNG\r\n\x1a\n")) return {};
#ifndef CIPHERCHAT_NATIVE
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly)) return {};
    QImageReader reader(&buffer,jpeg?"jpeg":"png");
    reader.setAutoDetectImageFormat(false);
    reader.setAutoTransform(true);
    const auto size=reader.size();
    if (size.isEmpty() || size.width()>4096 || size.height()>4096 ||
        qint64(size.width())*size.height()>4194304) return {};
    const auto image=reader.read();
    if (image.isNull() || image.size().isEmpty()) return {};
    const auto side=qMin(image.width(),image.height());
    const auto square=image.copy((image.width()-side)/2,(image.height()-side)/2,side,side)
        .scaled(extent,extent,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    QImage circle(extent,extent,QImage::Format_ARGB32_Premultiplied);
    circle.fill(Qt::transparent);
    QPainter p(&circle);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(square));
    p.drawEllipse(QRectF(0,0,extent,extent));
    p.end();
    QByteArray png;
    QBuffer out(&png);
    if (!out.open(QIODevice::WriteOnly) || !circle.save(&out,"PNG") || png.size()>limit) return {};
    return png;
#else
    auto png=Raster::convert(Raster::Portrait,bytes);
    return png.size()<=limit && Raster::size(png)==QSize(extent,extent) ? png : QByteArray{};
#endif
}
}

Art::Art(const QString &path) : vault(path+".portraits.vault") {
    QByteArray data;
    const auto status=vault.load(data);
    if (status==Vault::Status::Missing) { valid=true; return; }
    if (status!=Vault::Status::Ok) return;
    const auto doc=QJsonDocument::fromJson(data);
    if (!doc.isObject() || doc.object().size()>80) return;
    const auto values=doc.object();
    for (auto it=values.begin();it!=values.end();++it) {
        const auto encoded=it.value().toString();
        if (!allowed(it.key()) || encoded.size()>limit*4/3+4) return;
#ifndef CIPHERCHAT_NATIVE
        QBuffer buffer;
        buffer.setData(QByteArray::fromBase64(encoded.toLatin1(),QByteArray::AbortOnBase64DecodingErrors));
        if (!buffer.open(QIODevice::ReadOnly)) return;
        QImageReader reader(&buffer,"png");
        reader.setAutoDetectImageFormat(false);
        if (reader.size()!=QSize(extent,extent)) return;
#else
        const auto png=QByteArray::fromBase64(encoded.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        if (Raster::size(png)!=QSize(extent,extent)) return;
#endif
    }
    pictures=values;
    valid=true;
}

QString Art::portrait(QString key) const {
    const auto encoded=pictures.value(key).toString();
    return encoded.isEmpty() ? QString{} : prefix+encoded;
}

QString Art::replace(QString key, QUrl source) {
    if (!valid || !allowed(key)) return "本机头像不可用，请检查资料目录。";
    auto next=pictures;
    if (source.isEmpty()) next.remove(key);
    else {
        if (next.size()>=80 && !next.contains(key)) return "本机头像已达上限，请先还原其他头像。";
        const auto png=crop(source);
        if (png.isEmpty()) return "请选择本机 PNG 或 JPEG，最多 8 MiB、419 万像素，单边不超过 4096。";
        next.insert(key,QString::fromLatin1(png.toBase64()));
    }
    if (vault.save(QJsonDocument(next).toJson(QJsonDocument::Compact))!=Vault::Status::Ok)
        return "无法保存本机头像。";
    pictures=next;
    ++serial;
    emit changed();
    return {};
}

QVariantMap Art::badge(QString id, QString name, QString glyph) const {
    name=name.simplified();
    glyph=glyph.trimmed();
    QStringList parts;
    if (!glyph.isEmpty()) parts=letters(glyph,2);
    else if (!name.isEmpty()) {
        const auto words=name.split(' ',Qt::SkipEmptyParts);
        if (words.size()>1) {
            parts=letters(words.first(),1)+letters(words.last(),1);
        } else {
            auto tokens=letters(name,5);
            const bool han=name.at(0).script()==QChar::Script_Han;
            if (han && tokens.size()>=3 && tokens.size()<=4 &&
                (name.endsWith("同学") || name.endsWith("老师") || name.endsWith("先生") || name.endsWith("女士")))
                tokens.remove(tokens.size()-2,2);
            if (han && tokens.size()>=2 && tokens.size()<=4 && tokens.last()[0].script()==QChar::Script_Han)
                parts=tokens.mid(tokens.size()-2);
            else if (han && tokens.size()>1 && tokens[1][0].script()==QChar::Script_Latin) parts=tokens.mid(0,2);
            else parts=tokens.mid(0,1);
        }
        for (auto &part:parts) part=letters(part.toUpper(),1).join("");
    }
    if (parts.isEmpty()) parts.append("?");
    // 固定配色与显示名分开，改名不换色。
    quint32 tone=0;
    for (const auto c : (id.isEmpty()?name:id)) tone=tone*31u+c.unicode();
    return {{"text",parts.join("")},{"mini",parts.first()},{"wide",parts.size()>1},{"tone",int(tone%10)}};
}
