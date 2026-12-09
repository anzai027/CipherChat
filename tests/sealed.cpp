#include "messenger.h"
#include "secure.h"
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class Observer final : public MessageRouter {
public:
    explicit Observer(SecureRouter &router) : router(router) {}
    void route(ClientSession &s,const Message &m) override {
        if (m.type == "sealed") frames.append(m.fields);
        router.route(s,m);
    }
    void remove(ClientSession &s) override { router.remove(s); }
    SecureRouter &router;
    QList<QJsonObject> frames;
};
class Sealed : public QObject {
    Q_OBJECT
private slots:
    void exchange() {
        QTemporaryDir dir;
        const auto cert = dir.filePath("certs");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        SecureRouter router(dir.filePath("directory"));
        QVERIFY(router.ready());
        Observer observer(router);
        ChatServer server(&observer);
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        Messenger a(dir.filePath("alice")), b(dir.filePath("bob")), c(dir.filePath("carol"));
        QSignalSpy delivered(&a,&Messenger::delivered);
        QSignalSpy roster(&a,&Messenger::roster), received(&b,&Messenger::received),
                   isolated(&c,&Messenger::received), ack(&a,&Messenger::result), reply(&a,&Messenger::received);
        for (auto *client : {&a,&b,&c}) {
            connect(client,&Messenger::notice,this,[](QString code){ qInfo() << "notice" << code; });
            connect(client,&Messenger::stopped,this,[](QString code){ qInfo() << "disconnect" << code; });
            connect(client,&Messenger::result,this,[](QString,bool ok,QString code){ if (!ok) qInfo() << "send failed" << code; });
        }
        auto login = [&](Messenger &m,QString name){ m.login("localhost",server.port(),cert+"/ca.pem",name); };
        login(a,"Alice"); login(b,"Bob"); login(c,"Carol");
        QTRY_VERIFY(roster.size() && roster.last().first().toJsonArray().size() == 2);
        QTRY_VERIFY(a.accept(b.address()) && b.accept(a.address()));
        QCOMPARE(a.number(b.address()),b.number(a.address()));
        QVERIFY(a.verify(b.address(),b.number(a.address())));
        QCOMPARE(a.trust(b.address()),"verified");
        a.send(b.address(),QString::fromUtf8("第一条经过 TLS 的 Signal 密文"));
        for (int i=0;i<8;++i) a.send(b.address(),QString("burst/%1").arg(i));
        QTRY_COMPARE(received.size(),9);
        for (int i=0;i<8;++i) QCOMPARE(received.at(i+1)[1].toString(),QString("burst/%1").arg(i));
        QCOMPARE(received.first()[1].toString(),QString::fromUtf8("第一条经过 TLS 的 Signal 密文"));
        QTRY_COMPARE(ack.size(),9);
        QVERIFY(ack.first()[1].toBool());
        QVERIFY(a.session(b.address()) && b.session(a.address()));
        for (int i=0; i<4; ++i) b.send(a.address(),QString::number(i));
        QTRY_COMPARE(reply.size(),4);
        QCOMPARE(isolated.size(),0);
        QTRY_COMPARE(delivered.size(),9);
        QTRY_COMPARE(observer.frames.size(),26);
        for (const auto &fields : observer.frames) {
            QCOMPARE(fields.size(),3);
            QVERIFY(fields.contains("to") && fields.contains("id") && fields.contains("cipher"));
            QVERIFY(!QByteArray::fromBase64(fields["cipher"].toString().toLatin1()).contains("第一条"));
        }
        a.logout(); login(a,"Alice");
        QTRY_VERIFY(a.trust(b.address()) == "verified");
        a.send(b.address(),"after reconnect");
        QTRY_COMPARE(received.size(),10);
    }
};
QTEST_GUILESS_MAIN(Sealed)
#include "sealed.moc"
