#include "previews.h"
#include <QBuffer>
#include <QHash>
#ifndef CIPHERCHAT_NATIVE
#include <QImageReader>
#else
#include "raster.h"
#endif
#include <QMutex>
#ifndef CIPHERCHAT_NATIVE
#include <QQmlEngine>
#include <QQuickImageProvider>
#endif
#include <algorithm>
#include <utility>

struct Previews::Store {
    struct Picture {
        Link link;
#ifndef CIPHERCHAT_NATIVE
        QImage pixels;
#endif
        quint64 serial=0;
    };
    QMutex mutex;
    quint64 last=0;
    QHash<QString,Picture> photos;
};

#ifndef CIPHERCHAT_NATIVE
class Previews::Provider final : public QQuickImageProvider {
    std::shared_ptr<Store> store;
public:
    explicit Provider(const std::shared_ptr<Store> &state)
        : QQuickImageProvider(QQuickImageProvider::Image),store(state) {}

    QImage requestImage(const QString &id,QSize *size,const QSize &) override {
        bool ok;
        const auto number=id.toULongLong(&ok);
        if (!ok) return {};
        QMutexLocker lock(&store->mutex);
        for (const auto &item:std::as_const(store->photos)) {
            if (item.serial!=number) continue;
            if (size) *size=item.pixels.size();
            return item.pixels;
        }
        return {};
    }
};
#endif

Previews::Previews() : store(std::make_shared<Store>()) {}

#ifndef CIPHERCHAT_NATIVE
void Previews::mount(QQmlEngine &engine) {
    engine.addImageProvider("saved",new Provider(store));
}
#endif

bool Previews::insert(const QString &key,const QByteArray &png) {
    // 只接收本机生成的小图。
    if (key.isEmpty() || png.isEmpty() || png.size()>128*1024) return false;
#ifndef CIPHERCHAT_NATIVE
    QBuffer buffer;
    buffer.setData(png);
    if (!buffer.open(QIODevice::ReadOnly)) return false;
    QImageReader reader(&buffer,"png");
    reader.setAutoDetectImageFormat(false);
    const auto size=reader.size();
    if (size.isEmpty() || size.width()>248 || size.height()>156) return false;
    const auto image=reader.read();
    if (image.isNull() || image.size()!=size) return false;
#else
    const auto size=Raster::size(png);
    if (size.isEmpty() || size.width()>248 || size.height()>156 || Raster::convert(Raster::Check,png).isEmpty()) return false;
#endif
    QMutexLocker lock(&store->mutex);
    auto &photos=store->photos;
    if (photos.size()>=24 && !photos.contains(key)) {
        const auto oldest=std::min_element(photos.cbegin(),photos.cend(),[](const auto &a,const auto &b) {
            return a.serial<b.serial;
        });
        photos.erase(oldest);
    }
    const auto serial=++store->last;
    Link link{QStringLiteral("data:image/png;base64,")+QString::fromLatin1(png.toBase64()),
              QStringLiteral("image://saved/")+QString::number(serial),size};
#ifndef CIPHERCHAT_NATIVE
    photos.insert(key,Store::Picture{link,image,serial});
#else
    link.source=link.data;
    photos.insert(key,Store::Picture{link,serial});
#endif
    return true;
}

void Previews::remove(const QString &key) {
    QMutexLocker lock(&store->mutex);
    store->photos.remove(key);
}

void Previews::clear(const QString &prefix) {
    QMutexLocker lock(&store->mutex);
    store->photos.removeIf([&](auto it){ return it.key().startsWith(prefix); });
}

Previews::Link Previews::value(const QString &key) const {
    QMutexLocker lock(&store->mutex);
    return store->photos.value(key).link;
}
