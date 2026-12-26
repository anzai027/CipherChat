#include "attachment.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QtEndian>
#include <cstring>
#include <sodium.h>

namespace Attachment {
namespace {
using Stream = crypto_secretstream_xchacha20poly1305_state;
constexpr auto header = crypto_secretstream_xchacha20poly1305_HEADERBYTES;
constexpr auto extra = crypto_secretstream_xchacha20poly1305_ABYTES;
constexpr auto magic = "CCA1";
static_assert(crypto_secretstream_xchacha20poly1305_KEYBYTES == 32);

bool sodium() {
    static const bool ready = sodium_init() >= 0;
    return ready;
}

template<class T> void append(QByteArray &bytes,T value) {
    const auto pos=bytes.size();
    bytes.resize(pos+sizeof(T));
    qToBigEndian(value,bytes.data()+pos);
}

QByteArray context(const Description &description) {
    QByteArray bytes(magic);
    bytes+=description.attachment.toRfc4122();
    bytes+=description.blob.toRfc4122();
    append(bytes,quint64(description.size));
    for (const auto &field : {description.name.toUtf8(),description.media.toUtf8()}) {
        append(bytes,quint16(field.size()));
        bytes+=field;
    }
    return bytes;
}

const unsigned char *data(const QByteArray &bytes) {
    return reinterpret_cast<const unsigned char *>(bytes.constData());
}

unsigned char *buffer(QByteArray &bytes) {
    return reinterpret_cast<unsigned char *>(bytes.data());
}

bool read(QFile &source,QByteArray &bytes,qint64 size) {
    bytes.resize(size);
    qint64 pos=0;
    while (pos<size) {
        const auto count=source.read(bytes.data()+pos,size-pos);
        if (count<=0) return false;
        pos+=count;
    }
    return true;
}

bool write(QSaveFile &file,const QByteArray &bytes) {
    return file.write(bytes)==bytes.size();
}

bool input(QFile &source) {
    return source.isOpen() && source.isReadable() && !source.isSequential() && source.pos()==0;
}

bool end(QFile &source) {
    char next;
    return source.read(&next,1)==0;
}

bool target(const QFile &source,const QString &staging) {
    const QFileInfo file(staging);
    const auto path=file.canonicalFilePath();
    return !file.isSymLink() && (path.isEmpty() || path!=QFileInfo(source).canonicalFilePath());
}
}

bool Description::valid() const {
    if (attachment.isNull() || blob.isNull() || size<0 || size>limit || name.isEmpty() ||
        name.size()>240 || name.toUtf8().size()>240 || !name.isValidUtf16() ||
        name.front().isSpace() || name.back().isSpace() || name.endsWith(u'.')) return false;
    static const QRegularExpression invalid(QStringLiteral(R"cc([\\/:*?"<>|\p{Cc}\p{Cf}])cc"));
    static const QRegularExpression reserved(QStringLiteral(R"(^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|COM[0-9¹²³]|LPT[0-9¹²³])$)"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression mime(QStringLiteral(R"(\A[a-z0-9][a-z0-9!#$&^_.+-]{0,62}/[a-z0-9][a-z0-9!#$&^_.+-]{0,62}\z)"));
    return !invalid.match(name).hasMatch() && !reserved.match(name.section(u'.',0,0).trimmed()).hasMatch() &&
        mime.match(media).hasMatch();
}

Key::~Key() { sodium_memzero(bytes.data(),bytes.size()); }

bool Key::import(QByteArrayView value) {
    if (value.size()!=qsizetype(bytes.size()) || !sodium()) {
        sodium_memzero(bytes.data(),bytes.size());
        ready=false;
        return false;
    }
    std::memmove(bytes.data(),value.data(),bytes.size());
    ready=true;
    return true;
}

QByteArrayView Key::view() const {
    return ready ? QByteArrayView(reinterpret_cast<const char *>(bytes.data()),bytes.size()) : QByteArrayView{};
}

bool encoded(QStringView body) {
    return body.startsWith(QLatin1StringView(marker));
}

QString envelope(const Description &description,const Key &key) {
    if (!description.valid() || key.view().isEmpty()) return {};
    auto secret=key.view().toByteArray();
    const auto clear=qScopeGuard([&]{ sodium_memzero(secret.data(),secret.size()); });
    const QJsonObject object{{"attachment",description.attachment.toString(QUuid::WithoutBraces)},
        {"blob",description.blob.toString(QUuid::WithoutBraces)},{"size",description.size},
        {"name",description.name},{"media",description.media},{"key",QString::fromLatin1(secret.toBase64())}};
    return QString::fromLatin1(marker)+QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

bool inspect(QStringView body,Description &description,Key *key) {
    if (!encoded(body) || body.size()>2048) return false;
    const auto object=QJsonDocument::fromJson(body.sliced(sizeof(marker)-1).toUtf8()).object();
    Description parsed{QUuid(object.value("attachment").toString()),QUuid(object.value("blob").toString()),
        object.value("size").toInteger(-1),object.value("name").toString(),object.value("media").toString()};
    if (object.size()!=6 || !parsed.valid() ||
        object.value("attachment")!=parsed.attachment.toString(QUuid::WithoutBraces) ||
        object.value("blob")!=parsed.blob.toString(QUuid::WithoutBraces)) return false;
    auto secret=QByteArray::fromBase64(object.value("key").toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    const auto clear=qScopeGuard([&]{ sodium_memzero(secret.data(),secret.size()); });
    if (secret.size()!=32 || (key && !key->import(secret))) return false;
    description=std::move(parsed);
    return true;
}

qint64 Codec::sealedSize(qint64 size) {
    if (size<0 || size>limit) return -1;
    return 4+header+size+qMax(qint64(1),(size+chunk-1)/chunk)*(4+extra);
}

Error Codec::seal(QFile &source,const QString &staging,const Description &description,Key &key,
                  const Progress &progress) {
    if (key.ready) return Error::Key;
    if (!description.valid()) return Error::Description;
    if (!sodium()) return Error::Key;
    if (!input(source) || source.size()!=description.size) return Error::Read;
    if (!target(source,staging)) return Error::Write;
    Key fresh;
    crypto_secretstream_xchacha20poly1305_keygen(fresh.bytes.data());
    Stream state{};
    QByteArray prefix(magic), plain(chunk,Qt::Uninitialized), cipher(chunk+extra,Qt::Uninitialized);
    const auto clear=qScopeGuard([&] {
        sodium_memzero(&state,sizeof(state));
        sodium_memzero(plain.data(),plain.size());
    });
    prefix.resize(4+header);
    if (crypto_secretstream_xchacha20poly1305_init_push(&state,buffer(prefix)+4,fresh.bytes.data())!=0)
        return Error::Key;
    const auto ad=context(description);
    QSaveFile file(staging);
    if (!file.open(QIODevice::WriteOnly) || !write(file,prefix)) return Error::Write;
    qint64 pos=0;
    do {
        const auto size=qMin(chunk,description.size-pos);
        if (progress && !progress(pos,description.size)) return Error::Cancelled;
        if (!read(source,plain,size)) return Error::Read;
        pos+=size;
        const auto tag=pos==description.size ? crypto_secretstream_xchacha20poly1305_TAG_FINAL :
                                               crypto_secretstream_xchacha20poly1305_TAG_MESSAGE;
        unsigned long long length=0;
        if (crypto_secretstream_xchacha20poly1305_push(&state,buffer(cipher),&length,data(plain),size,
                data(ad),ad.size(),tag)!=0 || length!=size+extra) return Error::Authentication;
        sodium_memzero(plain.data(),plain.size());
        QByteArray frame;
        append(frame,quint32(length));
        if (!write(file,frame) || file.write(cipher.constData(),length)!=qint64(length)) return Error::Write;
    } while (pos<description.size);
    if (!end(source)) return Error::Read;
    if (progress && !progress(pos,pos)) return Error::Cancelled;
    if (!file.commit()) return Error::Write;
    key.bytes=fresh.bytes;
    key.ready=true;
    return Error::Ok;
}

Error Codec::open(QFile &source,const QString &staging,const Description &description,const Key &key,
                  const Progress &progress) {
    if (!description.valid()) return Error::Description;
    if (!key.ready || !sodium()) return Error::Key;
    if (!input(source)) return Error::Read;
    if (source.size()!=sealedSize(description.size)) return Error::Format;
    if (!target(source,staging)) return Error::Write;
    Stream state{};
    QByteArray prefix, frame, cipher, plain(chunk,Qt::Uninitialized);
    const auto clear=qScopeGuard([&] {
        sodium_memzero(&state,sizeof(state));
        sodium_memzero(plain.data(),plain.size());
    });
    if (!read(source,prefix,4+header) || !prefix.startsWith(magic)) return Error::Format;
    if (crypto_secretstream_xchacha20poly1305_init_pull(&state,data(prefix)+4,key.bytes.data())!=0)
        return Error::Authentication;
    const auto ad=context(description);
    QSaveFile file(staging);
    if (!file.open(QIODevice::WriteOnly)) return Error::Write;
    qint64 pos=0;
    do {
        if (progress && !progress(pos,description.size)) return Error::Cancelled;
        const auto size=qMin(chunk,description.size-pos);
        if (!read(source,frame,4) || qFromBigEndian<quint32>(frame.constData())!=size+extra ||
            !read(source,cipher,size+extra)) return Error::Format;
        unsigned long long length=0;
        unsigned char tag=0;
        if (crypto_secretstream_xchacha20poly1305_pull(&state,buffer(plain),&length,&tag,data(cipher),cipher.size(),
                data(ad),ad.size())!=0 || length!=size) return Error::Authentication;
        pos+=size;
        const auto expected=pos==description.size ? crypto_secretstream_xchacha20poly1305_TAG_FINAL :
                                                    crypto_secretstream_xchacha20poly1305_TAG_MESSAGE;
        if (tag!=expected) return Error::Format;
        if (file.write(plain.constData(),length)!=qint64(length)) return Error::Write;
        sodium_memzero(plain.data(),plain.size());
    } while (pos<description.size);
    if (!end(source)) return Error::Format;
    if (progress && !progress(pos,pos)) return Error::Cancelled;
    return file.commit() ? Error::Ok : Error::Write;
}
}
