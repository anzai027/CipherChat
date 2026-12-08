#include "device.h"
#include <QJsonDocument>
#include <QRandomGenerator>

namespace {
using Error = CryptoEngine::Error;
using Result = CryptoEngine::Result;

QString label(const CryptoEngine::Endpoint &peer) {
    return peer.account.toString(QUuid::WithoutBraces) + "/" + QString::number(peer.device);
}

QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
Result failed(Error error = Error::Invalid) { return {error, {}}; }
}

Device::Device(const QString &path) : vault(path) {
    QByteArray bytes;
    const auto status = vault.load(bytes);
    if (status == Vault::Status::Missing) {
        local = {QUuid::createUuid(), quint8(QRandomGenerator::system()->bounded(1, 128))};
        active = persist();
    } else if (status == Vault::Status::Ok) {
        const auto record = QJsonDocument::fromJson(bytes).object();
        local.account = QUuid(record.value("account").toString());
        const int device = record.value("device").toInt();
        if (record.value("version") != 1 || local.account.isNull() || device < 1 || device > 127 ||
            !record.value("queue").isObject()) return;
        local.device = quint8(device);
        queue = record.value("queue").toObject();
        active = engine.restore(QByteArray::fromBase64(record.value("engine").toString().toLatin1())).ok();
    }
}

bool Device::persist() {
    const auto snapshot = engine.save();
    if (!snapshot.ok()) return false;
    QJsonObject record{{"version", 1}, {"account", token(local.account)}, {"device", local.device},
                       {"engine", QString::fromLatin1(snapshot.data.toBase64())}, {"queue", queue}};
    return vault.save(QJsonDocument(record).toJson(QJsonDocument::Compact)) == Vault::Status::Ok;
}

Device::Result Device::change(const std::function<Result()> &operation) {
    if (!active) return failed(Error::Internal);
    auto result = operation();
    if (result.ok() && !persist()) {
        active = false;
        return failed(Error::Internal);
    }
    return result;
}

Device::Result Device::select(const CryptoEngine::Endpoint &peer) {
    return active ? engine.select(local, peer) : failed(Error::Internal);
}
Device::Result Device::identity() { return active ? engine.identity() : failed(Error::Internal); }
Device::Result Device::issue() { return change([&] { return engine.issue(); }); }
Device::Result Device::trust(const CryptoEngine::Endpoint &peer, const QByteArray &key) {
    return change([&] { auto r = select(peer); return r.ok() ? engine.trust(key) : r; });
}
Device::Result Device::number(const CryptoEngine::Endpoint &peer) {
    auto r = select(peer);
    return r.ok() ? engine.fingerprint() : r;
}
Device::Result Device::establish(const CryptoEngine::Endpoint &peer, const QByteArray &bundle) {
    return change([&] { auto r = select(peer); return r.ok() ? engine.establish(bundle) : r; });
}

Device::Result Device::seal(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &body) {
    if (id.isNull() || queue.contains(token(id)) || queue.size() >= 128 ||
        body.isEmpty() || body.size() > 8192) return failed();
    return change([&] {
        auto result = select(peer);
        if (!result.ok()) return result;
        QJsonObject content{{"v",1},{"type","chat"},{"id",token(id)},{"from",label(local)},
                            {"to",label(peer)},{"body",QString::fromLatin1(body.toBase64())}};
        result = engine.encrypt(QJsonDocument(content).toJson(QJsonDocument::Compact));
        if (result.ok()) queue.insert(token(id), QJsonObject{{"to",label(peer)},
                                   {"cipher",QString::fromLatin1(result.data.toBase64())}});
        return result;
    });
}

Device::Result Device::open(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &cipher) {
    if (id.isNull() || cipher.isEmpty() || cipher.size() > 49152) return failed();
    return change([&] {
        auto result = select(peer);
        if (!result.ok()) return result;
        const auto before = engine.save();
        if (!before.ok()) return before;
        result = engine.decrypt(cipher);
        if (!result.ok()) return result;
        const auto content = QJsonDocument::fromJson(result.data).object();
        const auto body = QByteArray::fromBase64Encoding(content.value("body").toString().toLatin1(),
                                                        QByteArray::AbortOnBase64DecodingErrors);
        if (content.size() != 6 || content.value("v") != 1 || content.value("type") != "chat" ||
            content.value("id") != token(id) || content.value("from") != label(peer) ||
            content.value("to") != label(local) || !body || body.decoded.isEmpty() || body.decoded.size() > 8192) {
            if (!engine.restore(before.data).ok()) active = false;
            return failed();
        }
        return Result{Error::Ok, body.decoded};
    });
}

QByteArray Device::retry(const CryptoEngine::Endpoint &peer, const QUuid &id) const {
    const auto item = queue.value(token(id)).toObject();
    if (!active || item.value("to") != label(peer)) return {};
    return QByteArray::fromBase64(item.value("cipher").toString().toLatin1());
}

bool Device::acknowledge(const QUuid &id) {
    if (!active || !queue.contains(token(id))) return false;
    queue.remove(token(id));
    if (!persist()) active = false;
    return active;
}
