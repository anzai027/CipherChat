#pragma once
#include "engine.h"
#include "vault.h"
#include <QJsonObject>
#include <functional>
#include <optional>

class Device final {
public:
    explicit Device(const QString &path);
    bool ready() const { return active; }
    CryptoEngine::Endpoint address() const { return local; }
    using Result = CryptoEngine::Result;
    Result identity();
    bool adopt(const QUuid &account);
    bool registerAccount();
    Result sign(const QByteArray &digest) { return active ? engine.sign(digest) : Result{CryptoEngine::Error::Internal, {}}; }
    Result issue();
    Result maintain();
    bool session(const CryptoEngine::Endpoint &peer);
    bool verified(const CryptoEngine::Endpoint &peer);
    bool verify(const CryptoEngine::Endpoint &peer, const QByteArray &number);
    QJsonObject pending() const { return active ? queue : QJsonObject{}; }
    Result trust(const CryptoEngine::Endpoint &peer, const QByteArray &key);
    bool replace(const CryptoEngine::Endpoint &peer,const QByteArray &key);
    QString check(const CryptoEngine::Endpoint &peer, const QByteArray &key) const;
    Result scan(const CryptoEngine::Endpoint &peer,const QByteArray &bytes = {});
    Result number(const CryptoEngine::Endpoint &peer);
    Result establish(const CryptoEngine::Endpoint &peer, const QByteArray &bundle);
    Result seal(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &body,
                bool archive = false, const QString &reply = {});
    struct Receipt { QUuid id; QByteArray cipher; bool delivered = false, read = false; QUuid original; QString reply; };
    Result open(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &cipher,
                Receipt *receipt = nullptr, bool archive = false);
    struct Group {
        QUuid room, message;
        qint64 epoch = 0;
        QByteArray head;
        bool valid() const;
        QJsonArray encode() const;
        static std::optional<Group> decode(const QJsonArray &row);
    };
    Result sealGroup(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group &group,
                     const QByteArray &body, const QString &reply = {});
    Result openGroup(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group &group,
                     const QByteArray &cipher, Receipt &receipt, bool confirmation = false,
                     const std::function<bool(const QUuid &)> &original = {});
    QByteArray retryGroup(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group &group) const;
    QJsonObject archived() const;
    QJsonObject groupArchive() const;
    void forget(const QString &entry);
    bool checkpoint();
    QUuid markRead(const CryptoEngine::Endpoint &peer,const QUuid &original);
    QUuid markGroupRead(const CryptoEngine::Endpoint &peer,const QUuid &original,const Group &group);
    bool discardGroup(const QUuid &id);
    bool isRead(const QString &id) const { return queue.value(id).toObject().contains("read"); }
    bool retireRead(const QString &id);
    bool discard(const QString &id,int progress,bool archive);
    QByteArray retry(const CryptoEngine::Endpoint &peer, const QUuid &id) const;
private:
    Result seal(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &body,
                bool archive, const QString &reply, const Group *group);
    Result open(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &cipher,
                Receipt *receipt, bool archive, const Group *group, bool confirmation = false,
                const std::function<bool(const QUuid &)> &original = {});
    QUuid markRead(const CryptoEngine::Endpoint &peer,const QUuid &original,const Group *group);
    QByteArray retry(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group *group) const;
    void recordGroup(const CryptoEngine::Endpoint &peer,const QUuid &id,const Group &group,
                     const QByteArray &body,const QString &reply);
    Result change(const std::function<Result()> &operation);
    bool persist();
    Result select(const CryptoEngine::Endpoint &peer);
    void record(const CryptoEngine::Endpoint &peer,const QUuid &id,bool mine,const QByteArray &body,const QString &reply);
    void recordProgress(const CryptoEngine::Endpoint &peer,const QUuid &id,int progress);
    Vault vault;
    CryptoEngine engine{CryptoEngine::Role::Alice};
    CryptoEngine::Endpoint local{};
    QJsonObject queue, verifiedNumbers, bindings, receipts, journal, invalidated;
    QStringList order;
    bool active = false, registered = false, retired = false;
};
