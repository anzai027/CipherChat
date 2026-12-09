#pragma once
#include "directory.h"
#include "network.h"

class SecureRouter final : public MessageRouter {
public:
    explicit SecureRouter(const QString &path) : directory(path) {}
    bool ready() const { return directory.ready(); }
    void route(ClientSession &session, const Message &message) override;
    void remove(ClientSession &session) override;
    static QByteArray digest(const QJsonObject &profile, const QByteArray &nonce, const QSslCertificate &cert);
private:
    struct Entry { QJsonObject profile; QByteArray challenge; bool online = false; bool listed = false; };
    void publish();
    Directory directory;
    QMap<ClientSession *,Entry> entries;
    QMap<QString,ClientSession *> devices;
};
