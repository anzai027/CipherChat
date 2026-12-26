#pragma once
#include <QtNetwork>
#include <QJsonObject>
#include <QTimer>


struct Message {
    QString type;
    QJsonObject fields;
    QJsonObject json() const;
};

class Protocol {
public:
    static constexpr int limit = 65536;
    static QByteArray digest(const QJsonObject &profile, const QByteArray &nonce, const QSslCertificate &cert);
    static QByteArray encode(const Message &message);
    static bool write(QSslSocket &socket, const Message &message);
    enum Result { More, Ready, Invalid };
    Result next(QIODevice &socket, Message &message);
private:
    QByteArray buffer;
};

class ClientSession : public QObject {
    Q_OBJECT
public:
    explicit ClientSession(QSslSocket *connection, QObject *parent);
    QSslSocket *socket;
    QString name;
    Protocol protocol;
    QTimer deadline;
    quint64 last = 0;
signals:
    void authenticated();
};

class MessageRouter {
public:
    virtual ~MessageRouter() = default;
    virtual void route(ClientSession &session, const Message &message);
    virtual void remove(ClientSession &session);
private:
    QMap<QString, ClientSession *> users;
    void publish();
};

class ChatServer : public QObject {
public:
    explicit ChatServer(MessageRouter *routes = nullptr);
    QString start(const QString &cert, const QString &key, quint16 port,
                  QHostAddress address = QHostAddress::LocalHost);
    quint16 port() const { return listener.serverPort(); }
private:
    static constexpr int capacity = 128;
    int sessions = 0;
    MessageRouter legacy;
    MessageRouter *router;
    QSslServer listener;
};

#ifndef CIPHERCHAT_SERVER_ONLY
class ChatClient : public QObject {
    Q_OBJECT
public:
    enum State { Offline, Connecting, Login, Online };
    ChatClient();
    ~ChatClient() override { socket.disconnect(this); }
    void open(const QString &host, quint16 port, const QString &ca, const QString &nick,
              const QString &peer = {}, int timeout = 5000);
    Q_INVOKABLE QString send(const QString &to, const QString &text);
    void close();
    State state() const { return phase; }
signals:
    void online();
    void users(QStringList names);
    void received(QString from, QString text);
    void result(QString id, bool accepted, QString reason);
    void stopped(QString reason);
private:
    void read();
    void finish(const QString &reason);
    QSslSocket socket;
    QTimer timer;
    Protocol protocol;
    State phase = Offline;
    QString name;
    quint64 serial = 0;
    QMap<QString, QDeadlineTimer> pending;
};
#endif
