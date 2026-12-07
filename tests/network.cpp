#include "network.h"
#include <QtTest>

class NetworkTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder;
    QProcess server;
    quint16 port = 0;
    QString cert(QString file) const { return folder.filePath("valid/" + file); }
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

    void cleanupTestCase() { server.kill(); server.waitForFinished(); }
};
QTEST_GUILESS_MAIN(NetworkTest)
#include "network.moc"
