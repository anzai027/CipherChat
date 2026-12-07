#include "network.h"

ChatClient::ChatClient() {
    connect(&socket, &QSslSocket::encrypted, this, [this] {
        if (phase != Connecting) return;
        phase = Login;
        if (!Protocol::write(socket, {"login", {{"name", name}}})) finish("login_write_failed");
    });
    connect(&socket, &QSslSocket::readyRead, this, &ChatClient::read);
    connect(&socket, &QSslSocket::errorOccurred, this, [this] { finish(socket.errorString()); });
    connect(&socket, &QSslSocket::disconnected, this, [this] { finish("disconnected"); });
    connect(&timer, &QTimer::timeout, this, [this] {
        if (phase != Online) { finish("connection_timeout"); return; }
        const auto ids = pending.keys();
        for (const auto &id : ids) {
            if (pending.contains(id) && pending.value(id).hasExpired()) {
                pending.remove(id);
                emit result(id, false, "ack_timeout");
            }
        }
    });
}

void ChatClient::open(const QString &host, quint16 port, const QString &ca, const QString &nick,
                      const QString &peer, int timeout) {
    if (phase != Offline) return;
    phase = Connecting;
    name = nick;
    protocol = {};
    auto roots = QSslCertificate::fromPath(ca);
    if (roots.isEmpty()) { finish("invalid_ca"); return; }
    auto config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_3);
    config.setCaCertificates(roots);
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    socket.setSslConfiguration(config);
    socket.setReadBufferSize(2 * Protocol::limit);
    timer.start(qMax(1, timeout));
    socket.connectToHostEncrypted(host, port, peer.isEmpty() ? host : peer);
}

void ChatClient::finish(const QString &reason) {
    if (phase == Offline) return;
    phase = Offline;
    timer.stop();
    const auto ids = pending.keys();
    pending.clear();
    socket.abort();
    for (const auto &id : ids) emit result(id, false, reason);
    emit stopped(reason);
}

void ChatClient::close() { finish("closed"); }

QString ChatClient::send(const QString &to, const QString &text) {
    auto id = QString::number(++serial);
    if (phase != Online || pending.size() >= 128 || text.isEmpty() || text.toUtf8().size() > 8192 ||
        !Protocol::write(socket, {"send", {{"to", to}, {"text", text}, {"id", id}}})) {
        emit result(id, false, "send_failed");
    } else {
        pending.insert(id, QDeadlineTimer(5000));
    }
    return id;
}

void ChatClient::read() {
    while (socket.bytesAvailable() && phase != Offline) {
        Message m;
        auto status = protocol.next(socket, m);
        if (status == Protocol::More) return;
        if (status == Protocol::Invalid) { finish("invalid_frame"); return; }
        const auto &f = m.fields;
        auto id = f.value("id").toString();
        if (m.type == "welcome" && phase == Login && f.isEmpty()) {
            phase = Online;
            timer.start(200);
            emit online();
        } else if (m.type == "error" && f.size() == 2 && f.value("code").isString() && f.value("id").isString()) {
            if (phase == Login) { finish(f.value("code").toString()); return; }
            if (pending.remove(id)) emit result(id, false, f.value("code").toString());
        } else if (phase == Online && m.type == "users" && f.size() == 1 && f.value("names").isArray()) {
            QStringList names;
            for (const auto &item : f.value("names").toArray()) {
                if (!item.isString()) { finish("invalid_users"); return; }
                names.append(item.toString());
            }
            emit users(names);
        } else if (phase == Online && m.type == "private" && f.size() == 2 &&
                   f.value("from").isString() && f.value("text").isString()) {
            emit received(f.value("from").toString(), f.value("text").toString());
        } else if (phase == Online && m.type == "ack" && f.size() == 1 && f.value("id").isString()) {
            if (pending.remove(id)) emit result(id, true, {});
        } else { finish("invalid_response"); return; }
    }
}
