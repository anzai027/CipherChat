#pragma once
#include "directory.h"
#include "network.h"

class Accounts;

class SecureRouter final : public MessageRouter {
public:
    explicit SecureRouter(const QString &path, Accounts *accounts = nullptr) : directory(path), accounts(accounts) {}
    bool ready() const { return directory.ready(); }
    void route(ClientSession &session, const Message &message) override;
    void remove(ClientSession &session) override;
    static QByteArray digest(const QJsonObject &profile, const QByteArray &nonce, const QSslCertificate &cert);
private:
    struct Entry { QJsonObject profile; QByteArray challenge; bool online = false; bool listed = false; };
    void publish();
    bool admit(const QString &user);
    Directory directory;
    Accounts *accounts;
    QList<QDeadlineTimer> attempts;
    QMap<QString,QList<QDeadlineTimer>> failures;
    QMap<ClientSession *,Entry> entries;
    QMap<QString,ClientSession *> devices;
};
