#include "network.h"

namespace {
bool nickname(const QString &name) {
    static const QRegularExpression valid(QStringLiteral("^[\\p{L}\\p{N}_-]{1,24}\\z"));
    return valid.match(name).hasMatch();
}

bool deliver(ClientSession &session, const Message &message) {
    if (Protocol::write(*session.socket, message)) return true;
    session.socket->abort();
    return false;
}
}

ClientSession::ClientSession(QSslSocket *connection, QObject *parent)
    : QObject(parent), socket(connection) {
    socket->setParent(this);
    socket->setReadBufferSize(2 * Protocol::limit);
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, socket, &QSslSocket::abort);
    deadline.start(5000);
}

void MessageRouter::publish() {
    Message list{"users", {{"names", QJsonArray::fromStringList(users.keys())}}};
    const auto peers = users.values();
    for (auto peer : peers) deliver(*peer, list);
}

void MessageRouter::remove(ClientSession &session) {
    if (users.value(session.name) == &session) {
        users.remove(session.name);
        publish();
    }
}

void MessageRouter::route(ClientSession &session, const Message &message) {
    const auto &f = message.fields;
    auto error = [&](QString code, QString id = {}) {
        deliver(session, {"error", {{"code", code}, {"id", id}}});
    };
    if (session.name.isEmpty()) {
        auto name = f.value("name").toString();
        if (message.type != "login" || f.size() != 1 || !nickname(name)) return error("invalid_login");
        if (users.contains(name)) return error("duplicate_name");
        session.name = name;
        session.deadline.stop();
        users.insert(name, &session);
        if (deliver(session, {"welcome", {}})) publish();
        return;
    }
    auto id = f.value("id").toString();
    auto to = f.value("to").toString();
    auto text = f.value("text").toString();
    bool ok;
    auto number = id.toULongLong(&ok);
    if (message.type != "send" || f.size() != 3 || !ok || QString::number(number) != id
        || number <= session.last || !nickname(to) || text.isEmpty() || text.toUtf8().size() > 8192)
        return error("invalid_message", id.left(20));
    session.last = number;
    auto peer = users.value(to);
    if (!peer) return error("offline", id);
    if (!deliver(*peer, {"private", {{"from", session.name}, {"text", text}}}))
        return error("unavailable", id);
    deliver(session, {"ack", {{"id", id}}});
}

ChatServer::ChatServer(MessageRouter *routes) : router(routes ? routes : &legacy) {
    connect(&listener, &QTcpServer::pendingConnectionAvailable, this, [this] {
        while (listener.hasPendingConnections()) {
            auto socket = qobject_cast<QSslSocket *>(listener.nextPendingConnection());
            if (!socket) continue;
            if (!socket->isEncrypted() || sessions >= capacity) {
                socket->abort();
                socket->deleteLater();
                continue;
            }
            auto session = new ClientSession(socket, this);
            ++sessions;
            auto read = [this, session] {
                while (session->socket->bytesAvailable()) {
                    Message message;
                    auto status = session->protocol.next(*session->socket, message);
                    if (status == Protocol::More) return;
                    if (status == Protocol::Invalid) { session->socket->abort(); return; }
                    router->route(*session, message);
                }
            };
            connect(socket, &QSslSocket::readyRead, session, read);
            connect(socket, &QSslSocket::disconnected, this, [this, session] {
                --sessions;
                router->remove(*session);
                session->deleteLater();
            });
            read();
        }
    });
}

QString ChatServer::start(const QString &cert, const QString &key, quint16 port, QHostAddress address) {
    auto chain = QSslCertificate::fromPath(cert);
    QFile file(key);
    if (chain.isEmpty()) return QStringLiteral("Cannot load server certificate");
    if (!file.open(QIODevice::ReadOnly)) return file.errorString();
    QSslKey secret(&file, QSsl::Rsa);
    if (secret.isNull()) return QStringLiteral("Cannot load server private key");
    auto config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_3);
    config.setLocalCertificateChain(chain);
    config.setPrivateKey(secret);
    listener.setSslConfiguration(config);
    listener.setHandshakeTimeout(5000);
    if (listener.listen(address, port)) return {};
    const auto reason = listener.serverError() == QAbstractSocket::AddressInUseError
        ? QStringLiteral("address in use") : QStringLiteral("listen failed");
    return QStringLiteral("Port %1: %2 (%3)").arg(port).arg(reason, listener.errorString());
}
