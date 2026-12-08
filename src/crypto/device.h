#pragma once
#include "engine.h"
#include "vault.h"
#include <QJsonObject>
#include <functional>

class Device final {
public:
    explicit Device(const QString &path);
    bool ready() const { return active; }
    CryptoEngine::Endpoint address() const { return local; }
    using Result = CryptoEngine::Result;
    Result identity();
    Result sign(const QByteArray &digest) { return active ? engine.sign(digest) : Result{CryptoEngine::Error::Internal, {}}; }
    Result issue();
    Result trust(const CryptoEngine::Endpoint &peer, const QByteArray &key);
    Result number(const CryptoEngine::Endpoint &peer);
    Result establish(const CryptoEngine::Endpoint &peer, const QByteArray &bundle);
    Result seal(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &body);
    Result open(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &cipher);
    QByteArray retry(const CryptoEngine::Endpoint &peer, const QUuid &id) const;
    bool acknowledge(const QUuid &id);
private:
    Result change(const std::function<Result()> &operation);
    bool persist();
    Result select(const CryptoEngine::Endpoint &peer);
    Vault vault;
    CryptoEngine engine{CryptoEngine::Role::Alice};
    CryptoEngine::Endpoint local{};
    QJsonObject queue;
    bool active = false;
};
