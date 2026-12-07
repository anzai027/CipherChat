#include "network.h"
#include <QtTest>
#include <QtEndian>

static QByteArray frame(const QByteArray &body) {
    QByteArray data(4, Qt::Uninitialized);
    qToBigEndian(quint32(body.size()), data.data());
    return data + body;
}

class NetworkTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder;
    QProcess server;
    quint16 port = 0;
    QString cert(QString file) const { return folder.filePath("valid/" + file); }
    void connectTls(QSslSocket &socket) {
        auto config = QSslConfiguration::defaultConfiguration();
        config.setCaCertificates(QSslCertificate::fromPath(cert("ca.pem")));
        config.setPeerVerifyMode(QSslSocket::VerifyPeer);
        config.setProtocol(QSsl::TlsV1_3);
        socket.setSslConfiguration(config);
        socket.connectToHostEncrypted("127.0.0.1", port);
        QVERIFY2(socket.waitForEncrypted(5000), qPrintable(socket.errorString()));
    }
    void read(QSslSocket &socket, Protocol &parser, Message &out, const QString &type) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 5000) {
            auto status = parser.next(socket, out);
            if (status == Protocol::Ready) {
                QCOMPARE(out.type, type);
                return;
            }
            QCOMPARE(status, Protocol::More);
            QVERIFY2(socket.waitForReadyRead(5000 - int(clock.elapsed())), qPrintable(socket.errorString()));
        }
        QFAIL("response timeout");
    }
private slots:
    void initTestCase() {
        for (const auto name : {"valid", "other"}) {
            QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
                {qEnvironmentVariable("CERT_SCRIPT"), folder.filePath(name)}), 0);
        }
        server.start(QCoreApplication::applicationDirPath() + "/chat_server",
                     {cert("server.pem"), cert("server.key"), "0"});
        QVERIFY(server.waitForReadyRead());
        auto line = server.readLine().split(' ');
        port = line.value(4).toUShort();
        QVERIFY(port);
    }

    void frames() {
        Message out;
        auto frame = Protocol::encode({"login", {{"name", "张三"}}});
        QByteArray data;
        QBuffer device(&data);
        QVERIFY(device.open(QIODevice::ReadOnly));
        Protocol parser;
        for (auto byte : frame.first(frame.size() - 1)) {
            data.append(byte);
            QCOMPARE(parser.next(device, out), Protocol::More);
        }
        data += frame.last(1) + frame;
        QCOMPARE(parser.next(device, out), Protocol::Ready);
        QCOMPARE(out.fields.value("name").toString(), QString("张三"));
        QCOMPARE(parser.next(device, out), Protocol::Ready);
        for (auto bad : {"00000000", "00010001", "000000017b", "000000025b5d"}) {
            data = QByteArray::fromHex(bad);
            device.seek(0);
            Protocol fresh;
            QCOMPARE(fresh.next(device, out), Protocol::Invalid);
        }
    }

    void routing() {
        ChatClient alice, bob, eve, duplicate;
        QSignalSpy lists(&alice, &ChatClient::users), replies(&alice, &ChatClient::result);
        QSignalSpy inbox(&bob, &ChatClient::received), other(&eve, &ChatClient::received);
        QSignalSpy rejected(&duplicate, &ChatClient::stopped);
        for (auto pair : {std::pair{&alice, "Alice"}, {&bob, "小明"}, {&eve, "Eve"}})
            pair.first->open("127.0.0.1", port, cert("ca.pem"), pair.second);
        QTRY_VERIFY_WITH_TIMEOUT(!lists.isEmpty() && lists.last()[0].toStringList().size() == 3, 8000);
        duplicate.open("localhost", port, cert("ca.pem"), "Alice");
        QTRY_COMPARE(rejected.size(), 1);
        QCOMPARE(rejected.first()[0].toString(), QString("duplicate_name"));
        QStringList texts{"你好，世界！", QString(2700, QChar(0x4e2d))};
        for (int i = 0; i < 16; ++i) texts.append(QString::number(i));
        for (const auto &text : texts) alice.send("小明", text);
        QTRY_COMPARE(inbox.size(), texts.size());
        QTRY_COMPARE(replies.size(), texts.size());
        for (int i = 0; i < texts.size(); ++i) {
            QCOMPARE(inbox[i][0].toString(), QString("Alice"));
            QCOMPARE(inbox[i][1].toString(), texts[i]);
            QCOMPARE(replies[i][0].toString(), QString::number(i + 1));
            QVERIFY(replies[i][1].toBool());
        }
        bob.close();
        QTRY_COMPARE(lists.last()[0].toStringList().size(), 2);
        alice.send("小明", "离线");
        QTRY_COMPARE(replies.last()[2].toString(), QString("offline"));
        QCOMPARE(other.size(), 0);
        QCOMPARE(alice.state(), ChatClient::Online);
        alice.close();
        alice.send("Eve", "失败");
        QCOMPARE(replies.last()[2].toString(), QString("send_failed"));
    }

    void segmentation() {
        // 固定种子使每次分片测试可以复现。
        QRandomGenerator random(20261207);
        QByteArray stream;
        for (int i = 0; i < 100; ++i)
            stream += Protocol::encode({"login", {{"name", QString::number(i)}}});
        QByteArray visible;
        QBuffer socket(&visible);
        QVERIFY(socket.open(QIODevice::ReadOnly));
        Protocol parser;
        Message out;
        int index = 0;
        for (qsizetype at = 0; at < stream.size();) {
            auto part = stream.mid(at, 1 + random.bounded(70));
            visible += part;
            at += part.size();
            while (true) {
                auto status = parser.next(socket, out);
                if (status == Protocol::More) break;
                QCOMPARE(status, Protocol::Ready);
                QCOMPARE(out.fields.value("name").toString(), QString::number(index++));
            }
        }
        QCOMPARE(index, 100);
        auto login = Protocol::encode({"login", {{"name", "Q"}}});
        visible += login + login.left(2);
        QCOMPARE(parser.next(socket, out), Protocol::Ready);
        QCOMPARE(parser.next(socket, out), Protocol::More);
        visible += login.mid(2);
        QCOMPARE(parser.next(socket, out), Protocol::Ready);
    }

    void bounds() {
        QByteArray body = "{\"type\":\"test\"";
        body += QByteArray(Protocol::limit - body.size() - 1, ' ');
        body += '}';
        QByteArray data = frame(body);
        QBuffer socket(&data);
        QVERIFY(socket.open(QIODevice::ReadOnly));
        Protocol parser;
        Message message;
        QCOMPARE(parser.next(socket, message), Protocol::Ready);
        QCOMPARE(message.type, QString("test"));
        for (int i = 0; i < 2048; ++i) {
            data = i % 2 ? QByteArray::fromHex("ffffffff") : frame("{}");
            QVERIFY(socket.seek(0));
            Protocol fresh;
            QCOMPARE(fresh.next(socket, message), Protocol::Invalid);
        }
        for (const auto &body : {QByteArray(), QByteArray("{\"type\":3}"), QByteArray("{\"type\":\"\"}")}) {
            data = frame(body);
            QVERIFY(socket.seek(0));
            Protocol fresh;
            QCOMPARE(fresh.next(socket, message), Protocol::Invalid);
        }
    }

    void windows() {
        ChatClient observer;
        QSignalSpy lists(&observer, &ChatClient::users);
        observer.open("localhost", port, cert("ca.pem"), "observer");
        QTRY_VERIFY(observer.state() == ChatClient::Online);
        QProcess first, second, third;
        int index = 0;
        for (auto process : {&first, &second, &third}) {
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("QT_QPA_PLATFORM", "offscreen");
            env.insert("QT_QUICK_BACKEND", "software");
            process->setProcessEnvironment(env);
            process->start(QCoreApplication::applicationDirPath() + "/chat_client",
                           {"localhost", QString::number(port), cert("ca.pem"), QString("gui%1").arg(++index)});
        }
        QTRY_VERIFY_WITH_TIMEOUT(!lists.isEmpty() && lists.last()[0].toStringList().size() == 4, 10000);
        for (auto process : {&first, &second, &third}) {
            process->kill();
            QVERIFY(process->waitForFinished());
        }
        QTRY_COMPARE(lists.last()[0].toStringList(), QStringList{"observer"});
    }

    void certificateErrors() {
        for (bool wrong : {false, true}) {
            ChatClient client;
            QSignalSpy stopped(&client, &ChatClient::stopped), accepted(&client, &ChatClient::online);
            client.open("127.0.0.1", port, wrong ? folder.filePath("other/ca.pem") : cert("ca.pem"),
                        "test", wrong ? "localhost" : "wrong.invalid");
            QTRY_COMPARE(stopped.size(), 1);
            QCOMPARE(accepted.size(), 0);
            QVERIFY2(stopped.first()[0].toString() != "connection_timeout", "TLS rejection expected");
        }
    }

    void timeout() {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        ChatClient client;
        QSignalSpy stopped(&client, &ChatClient::stopped);
        client.open("127.0.0.1", silent.serverPort(), cert("ca.pem"), "test", {}, 250);
        QTRY_COMPARE(stopped.size(), 1);
        QCOMPARE(stopped.first()[0].toString(), QString("connection_timeout"));
    }

    void expired() {
        // 沿用同一信任根、主机名和公钥，仅更换有效期。
        auto path = cert("expired.pem");
        QCOMPARE(QProcess::execute("openssl", {"x509", "-req", "-in", cert("server.csr"),
            "-CA", cert("ca.pem"), "-CAkey", cert("ca.key"), "-set_serial", "22",
            "-extfile", cert("server.ext"), "-not_before", "20200101000000Z",
            "-not_after", "20200102000000Z", "-out", path}), 0);
        QProcess verify;
        verify.setProcessChannelMode(QProcess::MergedChannels);
        verify.start("openssl", {"verify", "-CAfile", cert("ca.pem"), "-purpose", "sslserver",
                                 "-verify_ip", "127.0.0.1", path});
        QVERIFY(verify.waitForFinished());
        QVERIFY(verify.exitCode() != 0);
        QVERIFY(verify.readAll().contains("certificate has expired"));
        ChatServer old;
        QVERIFY(old.start(path, cert("server.key"), 0));
        ChatClient client;
        QSignalSpy stopped(&client, &ChatClient::stopped), accepted(&client, &ChatClient::online);
        client.open("127.0.0.1", old.port(), cert("ca.pem"), "Expired");
        QTRY_COMPARE(stopped.size(), 1);
        QCOMPARE(client.state(), ChatClient::Offline);
        QCOMPARE(accepted.size(), 0);
        QVERIFY(stopped.first()[0].toString() != "connection_timeout");
        client.open("127.0.0.1", port, cert("ca.pem"), "Expired");
        QTRY_COMPARE(accepted.size(), 1);
    }

    void missingCa() {
        ChatClient client;
        QSignalSpy stopped(&client, &ChatClient::stopped), accepted(&client, &ChatClient::online);
        client.open("127.0.0.1", port, folder.filePath("absent.pem"), "NoCA");
        QCOMPARE(stopped.size(), 1);
        QCOMPARE(stopped.first()[0].toString(), QString("invalid_ca"));
        QCOMPARE(accepted.size(), 0);
        QCOMPARE(client.state(), ChatClient::Offline);
    }

    void plaintext() {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, port);
        QVERIFY(socket.waitForConnected());
        auto login = Protocol::encode({"login", {{"name", "Plain"}}});
        QCOMPARE(socket.write(login), login.size());
        socket.flush();
        QTRY_COMPARE_WITH_TIMEOUT(socket.state(), QAbstractSocket::UnconnectedState, 7000);
        auto bytes = socket.readAll();
        QVERIFY(!bytes.contains("welcome"));
        QVERIFY(!bytes.contains("users"));
    }

    void wire() {
        QSslSocket probe;
        connectTls(probe);
        QCOMPARE(probe.sessionProtocol(), QSsl::TlsV1_3);
        QVERIFY(!probe.sessionCipher().name().isEmpty());
        qInfo().noquote() << "TLS-07" << probe.sessionCipher().protocolString()
                          << probe.sessionCipher().name() << QSslSocket::activeBackend()
                          << QSslSocket::sslLibraryVersionString();
        probe.abort();
        QTcpServer relay;
        QVERIFY(relay.listen(QHostAddress::LocalHost));
        ChatClient client;
        QSignalSpy inbox(&client, &ChatClient::received), ack(&client, &ChatClient::result);
        client.open("127.0.0.1", relay.serverPort(), cert("ca.pem"), "Wire");
        QTRY_VERIFY(relay.hasPendingConnections());
        auto incoming = relay.nextPendingConnection();
        QTcpSocket upstream;
        upstream.connectToHost(QHostAddress::LocalHost, port);
        QVERIFY(upstream.waitForConnected());
        QByteArray sent, received;
        auto forward = [&] {
            auto bytes = incoming->readAll();
            sent += bytes;
            upstream.write(bytes);
        };
        auto backward = [&] {
            auto bytes = upstream.readAll();
            received += bytes;
            incoming->write(bytes);
        };
        connect(incoming, &QTcpSocket::readyRead, &upstream, forward);
        connect(&upstream, &QTcpSocket::readyRead, &upstream, backward);
        forward();
        QTRY_COMPARE(client.state(), ChatClient::Online);
        sent.clear();
        received.clear();
        auto marker = QUuid::createUuid().toString(QUuid::WithoutBraces);
        client.send("Wire", marker);
        QTRY_COMPARE(inbox.size(), 1);
        QTRY_COMPARE(ack.size(), 1);
        QCOMPARE(inbox.first()[1].toString(), marker);
        QVERIFY(ack.first()[1].toBool());
        QVERIFY(sent.size() > marker.size() && received.size() > marker.size());
        QVERIFY(!sent.contains(marker.toLatin1()) && !received.contains(marker.toLatin1()));
        qInfo() << "TLS-10 wire bytes, client/server" << sent.size() << received.size();
        client.close();
        disconnect(incoming, nullptr, &upstream, nullptr);
        disconnect(&upstream, nullptr, &upstream, nullptr);
    }

    void occupied() {
        QProcess another;
        another.setProcessChannelMode(QProcess::MergedChannels);
        auto exe = QCoreApplication::applicationDirPath() + "/chat_server";
        another.start(exe, {cert("server.pem"), cert("server.key"), QString::number(port)});
        QVERIFY(another.waitForFinished());
        QCOMPARE(another.exitCode(), 1);
        auto reason = another.readAll();
        qInfo().noquote() << "NET-17 default output bytes" << reason.size() << reason.trimmed();
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("QT_FORCE_STDERR_LOGGING", "1");
        another.setProcessEnvironment(env);
        another.start(exe, {cert("server.pem"), cert("server.key"), QString::number(port)});
        QVERIFY(another.waitForFinished());
        QCOMPARE(another.exitCode(), 1);
        auto forced = another.readAll();
        qInfo().noquote() << "NET-17 forced stderr bytes" << forced.size() << forced.trimmed();
        QEXPECT_FAIL("", "NET-17: listener does not report the occupied port to the caller", Continue);
        QVERIFY(reason.contains(QByteArray::number(port)) && reason.contains("in use"));
    }

    void disconnections() {
        QProcess another;
        auto exe = QCoreApplication::applicationDirPath() + "/chat_server";
        another.start(exe, {cert("server.pem"), cert("server.key"), "0"});
        QVERIFY(another.waitForReadyRead());
        auto other = another.readLine().split(' ').value(4).toUShort();
        QVERIFY(other);
        ChatClient client;
        QSignalSpy stopped(&client, &ChatClient::stopped);
        client.open("127.0.0.1", other, cert("ca.pem"), "Drop");
        QTRY_COMPARE(client.state(), ChatClient::Online);
        another.kill();
        QVERIFY(another.waitForFinished());
        QTRY_COMPARE(stopped.size(), 1);
        QCOMPARE(client.state(), ChatClient::Offline);
        client.open("127.0.0.1", other, cert("ca.pem"), "Drop");
        QTRY_COMPARE(stopped.size(), 2);
        QCOMPARE(client.state(), ChatClient::Offline);
        QVERIFY(!stopped.last()[0].toString().isEmpty());
    }

    void reconnect() {
        ChatClient observer, client;
        QSignalSpy lists(&observer, &ChatClient::users), stopped(&client, &ChatClient::stopped);
        observer.open("127.0.0.1", port, cert("ca.pem"), "Observe");
        QTRY_VERIFY(!lists.isEmpty());
        for (int i = 0; i < 20; ++i) {
            client.open("127.0.0.1", port, cert("ca.pem"), "Repeat");
            QTRY_COMPARE(client.state(), ChatClient::Online);
            QTRY_VERIFY(lists.last()[0].toStringList().contains("Repeat"));
            client.close();
            QCOMPARE(client.state(), ChatClient::Offline);
            QTRY_VERIFY(!lists.last()[0].toStringList().contains("Repeat"));
            QCOMPARE(stopped.size(), i + 1);
        }
    }

    void validation() {
        QSslSocket socket;
        connectTls(socket);
        Protocol parser;
        Message message;
        QVERIFY(Protocol::write(socket, {"login", {{"name", "Validate"}}}));
        read(socket, parser, message, "welcome");
        read(socket, parser, message, "users");
        QJsonObject valid{{"id", "1"}, {"to", "Validate"}, {"text", "fixture"}};
        auto extra = valid;
        extra.insert("from", "Other");
        auto missing = valid;
        missing.remove("to");
        auto wrong = valid;
        wrong.insert("text", 123);
        for (const Message &bad : {Message{"send", extra}, Message{"send", missing},
                                   Message{"send", wrong}, Message{"unknown", valid}}) {
            QVERIFY(Protocol::write(socket, bad));
            read(socket, parser, message, "error");
            QCOMPARE(message.fields.value("code").toString(), QString("invalid_message"));
        }
        QVERIFY(Protocol::write(socket, {"send", valid}));
        read(socket, parser, message, "private");
        QCOMPARE(message.fields.value("from").toString(), QString("Validate"));
        read(socket, parser, message, "ack");
        ChatClient observer;
        QSignalSpy lists(&observer, &ChatClient::users), inbox(&observer, &ChatClient::received);
        observer.open("127.0.0.1", port, cert("ca.pem"), "Witness");
        QTRY_VERIFY(!lists.isEmpty() && lists.last()[0].toStringList().contains("Validate"));
        valid.insert("to", "Witness");
        valid.insert("id", "2");
        auto partial = Protocol::encode({"send", valid}).chopped(2);
        QCOMPARE(socket.write(partial), partial.size());
        socket.disconnectFromHost();
        QTRY_VERIFY(!lists.last()[0].toStringList().contains("Validate"));
        QCOMPARE(inbox.size(), 0);
    }

    void cleanupTestCase() { server.kill(); server.waitForFinished(); }
};
QTEST_GUILESS_MAIN(NetworkTest)
#include "network.moc"
