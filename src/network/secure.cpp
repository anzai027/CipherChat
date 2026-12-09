#include "secure.h"
#include "engine.h"

namespace {
bool write(ClientSession &s, QString type, QJsonObject fields = {}) {
    if (Protocol::write(*s.socket, {type, fields})) return true;
    s.socket->abort();
    return false;
}
QUuid uuid(const QJsonValue &value) {
    const QUuid id(value.toString());
    return id.toString(QUuid::WithoutBraces) == value.toString() ? id : QUuid{};
}
QByteArray decode(const QJsonValue &v) {
    return QByteArray::fromBase64(v.toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
}
}

QByteArray SecureRouter::digest(const QJsonObject &profile, const QByteArray &nonce, const QSslCertificate &cert) {
    QJsonArray transcript{"cipherchat/login/1", profile, QString::fromLatin1(nonce.toHex()),
                          QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex())};
    return QCryptographicHash::hash(QJsonDocument(transcript).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
}

void SecureRouter::publish() {
    QJsonArray roster;
    for (const auto &e : std::as_const(entries)) if (e.listed) roster.append(e.profile);
    for (auto *s : devices.values()) write(*s,"roster",{{"devices",roster}});
}
void SecureRouter::remove(ClientSession &s) {
    const auto entry = entries.take(&s);
    if (entry.online) {
        devices.remove(entry.profile.value("account").toString());
        publish();
    }
}

void SecureRouter::route(ClientSession &s, const Message &msg) {
    const auto &f = msg.fields;
    const auto id = f.value("id").toString();
    auto error = [&](QString reason) { write(s,"error",{{"code",reason},{"id",id.left(36)}}); };
    auto &entry = entries[&s];
    if (!entry.online) {
        if (msg.type == "hello" && entry.challenge.isEmpty()) {
            static const QRegularExpression nick(QStringLiteral("^[\\p{L}\\p{N}_-]{1,24}\\z"));
            if (f.size() != 4 || uuid(f.value("account")).isNull() || !nick.match(f.value("name").toString()).hasMatch() ||
                f.value("device").toInt() < 1 || f.value("device").toInt() > 127 || decode(f.value("key")).size() != 33)
                return error("invalid_login");
            entry.profile = f;
            std::array<quint32,8> random;
            QRandomGenerator::system()->fillRange(random.data(),random.size());
            QByteArray nonce(reinterpret_cast<const char *>(random.data()),sizeof(random));
            entry.challenge = digest(f,nonce,s.socket->localCertificate());
            write(s,"challenge",{{"nonce",QString::fromLatin1(nonce.toBase64())}});
            return;
        }
        if (msg.type != "proof" || f.size() != 1 || entry.challenge.isEmpty()) return error("authentication_required");
        const auto profile = entry.profile;
        const auto key = decode(profile.value("key"));
        if (!CryptoEngine::verify(key,std::exchange(entry.challenge,{}),decode(f.value("signature")))) return error("invalid_proof");
        const auto account = profile.value("account").toString(), name = profile.value("name").toString();
        for (const auto &e : std::as_const(entries))
            if (e.online && e.profile.value("name") == name) return error("duplicate_name");
        if (devices.contains(account) || !directory.bind(QUuid(account),profile.value("device").toInt(),key))
            return error("identity_conflict");
        devices.insert(account,&s);
        s.name = name;
        entry.online = true;
        s.deadline.stop();
        const auto stock = directory.available(QUuid(account));
        entry.listed = stock > 0;
        if (write(s,"welcome",{{"stock",stock}}) && entry.listed) publish();
        return;
    }
    const QUuid owner(entry.profile.value("account").toString());
    if (msg.type == "upload" && f.size() == 1) {
        if (!directory.upload(owner,decode(f.value("bundle")))) return error("invalid_bundle");
        if (!entry.listed) {
            entry.listed = true;
            publish();
        }
        write(s,"published");
        return;
    }
    const auto to = uuid(f.value("to")), serial = uuid(f.value("id"));
    if (to.isNull() || serial.isNull() || to == owner) return error("invalid_envelope");
    const auto target = devices.value(to.toString(QUuid::WithoutBraces));
    if (!target) return error("offline");
    if (msg.type == "claim" && f.size() == 2) {
        auto bytes = directory.claim(to,owner,serial);
        if (bytes.isEmpty()) return error("no_prekey");
        write(s,"bundle",{{"id",id},{"from",f.value("to")},{"material",QString::fromLatin1(bytes.toBase64())}});
        return;
    }
    const auto bytes = decode(f.value("cipher"));
    if (msg.type != "sealed" || f.size() != 3 || bytes.size() < 2 || bytes.size() > 45000 ||
        (bytes.front() != 2 && bytes.front() != 3)) return error("invalid_envelope");
    if (!write(*target,"sealed",{{"from",entry.profile.value("account")},{"id",id},{"cipher",f.value("cipher")}}))
        return error("unavailable");
    write(s,"ack",{{"id",id}});
}
