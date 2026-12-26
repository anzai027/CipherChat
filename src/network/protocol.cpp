#include "network.h"
#include <QtEndian>

QJsonObject Message::json() const {
    auto object = fields;
    object.insert("type", type);
    return object;
}

QByteArray Protocol::encode(const Message &message) {
    auto body = QJsonDocument(message.json()).toJson(QJsonDocument::Compact);
    if (body.size() > limit) return {};
    QByteArray frame(4, Qt::Uninitialized);
    qToBigEndian(quint32(body.size()), frame.data());
    return frame + body;
}

bool Protocol::write(QSslSocket &socket, const Message &message) {
    auto frame = encode(message);
    return socket.isEncrypted() && !frame.isEmpty()
        && socket.bytesToWrite() + socket.encryptedBytesToWrite() < 8 * limit
        && socket.write(frame) == frame.size();
}

Protocol::Result Protocol::next(QIODevice &socket, Message &message) {
    if (buffer.size() < 4) buffer += socket.read(4 - buffer.size());
    if (buffer.size() < 4) return More;
    auto size = qFromBigEndian<quint32>(buffer.constData());
    if (!size || size > limit) return Invalid;
    buffer += socket.read(4 + size - buffer.size());
    if (buffer.size() < 4 + size) return More;
    auto doc = QJsonDocument::fromJson(buffer.mid(4));
    buffer.clear();
    if (!doc.isObject()) return Invalid;
    auto fields = doc.object();
    auto type = fields.take("type");
    if (!type.isString() || type.toString().isEmpty()) return Invalid;
    message = {type.toString(), fields};
    return Ready;
}

QByteArray Protocol::digest(const QJsonObject &profile, const QByteArray &nonce, const QSslCertificate &cert) {
    QJsonArray transcript{"cipherchat/login/1", profile, QString::fromLatin1(nonce.toHex()),
                          QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex())};
    return QCryptographicHash::hash(QJsonDocument(transcript).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
}
