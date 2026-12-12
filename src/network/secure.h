#pragma once
#include "directory.h"
#include "network.h"

class Accounts;
class Spool;
class GroupLedger;
class BlobStore;
struct GroupMember;

class SecureRouter final : public MessageRouter {
public:
    explicit SecureRouter(const QString &path, Accounts *accounts = nullptr, Spool *spool = nullptr,
                          GroupLedger *groups = nullptr, BlobStore *blobs = nullptr)
        : directory(path), accounts(accounts), spool(spool), groups(groups), blobs(blobs) {}
    bool ready() const { return directory.ready(); }
    void route(ClientSession &session, const Message &message) override;
    void remove(ClientSession &session) override;
    bool sweep(qint64 now);
    static QByteArray digest(const QJsonObject &profile, const QByteArray &nonce, const QSslCertificate &cert);
private:
    struct Entry {
        QJsonObject profile;
        QByteArray challenge;
        QSet<QPair<QUuid,QUuid>> offered;
        QSet<QPair<QUuid,QUuid>> watched;
        QDeadlineTimer pull;
        QDeadlineTimer lookup;
        QDeadlineTimer groupWrite;
        bool online = false, listed = false, closing = false;
    };
    void publish();
    void dispatch(ClientSession &s);
    bool admit(const QString &user);
    void attachment(ClientSession &session,const Message &message,const GroupMember &actor);
    Directory directory;
    Accounts *accounts;
    Spool *spool;
    GroupLedger *groups;
    BlobStore *blobs;
    QList<QDeadlineTimer> attempts;
    QMap<QString,QList<QDeadlineTimer>> failures;
    QMap<ClientSession *,Entry> entries;
    QMap<QString,ClientSession *> devices;
};
