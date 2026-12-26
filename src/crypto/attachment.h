#pragma once

#include <QByteArray>
#include <QString>
#include <QUuid>
#include <array>
#include <functional>

class QFile;

namespace Attachment {
inline constexpr qint64 chunk = 64 * 1024;
inline constexpr qint64 limit = 100 * 1024 * 1024;
inline constexpr char marker[] = "\x1e" "CipherChat/attachment/1\n";

struct Description {
    QUuid attachment, blob;
    qint64 size = -1;
    QString name, media;

    bool valid() const;
};

class Key final {
public:
    Key() = default;
    ~Key();
    Key(const Key &) = delete;
    Key &operator=(const Key &) = delete;

    bool import(QByteArrayView bytes);
    QByteArrayView view() const;

private:
    friend class Codec;
    std::array<unsigned char,32> bytes{};
    bool ready = false;
};

QString envelope(const Description &description,const Key &key);
bool inspect(QStringView body,Description &description,Key *key=nullptr);
bool encoded(QStringView body);

enum class Error { Ok, Description, Key, Read, Write, Format, Authentication, Cancelled };
using Progress = std::function<bool(qint64,qint64)>;

class Codec final {
public:
    static qint64 sealedSize(qint64 size);
    static Error seal(QFile &source,const QString &staging,const Description &description,Key &key,
                      const Progress &progress={});
    static Error open(QFile &source,const QString &staging,const Description &description,const Key &key,
                      const Progress &progress={});
};
}
