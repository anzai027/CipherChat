#include "panel.h"
#include "accounts.h"
#include "secure.h"
#include "spool.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

class Inspector final : public MessageRouter {
public:
    explicit Inspector(const QString &path) : router(path) {}
    void route(ClientSession &s,const Message &m) override {
        router.route(s,m);
        if (!s.name.isEmpty()) clients.insert(s.name,&s);
    }
    void remove(ClientSession &s) override { clients.remove(s.name); router.remove(s); }
    SecureRouter router;
    QMap<QString,ClientSession*> clients;
};

class PanelTest : public QObject {
    Q_OBJECT
    void shot(QQuickWindow *view,const QString &name,const char *variable="E2EE_EVIDENCE") {
        const auto dir=qEnvironmentVariable(variable);
        if (dir.isEmpty()) return;
        QTest::qWait(200);
        const auto image=view->grabWindow();
        QVERIFY(!image.isNull() && image.save(dir+"/"+name+".png"));
    }
private slots:
    void accounts() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QCoreApplication::setOrganizationName("CipherChatAccountTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        const auto cert=temp.filePath("certs");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        Accounts records(temp.filePath("accounts"));
        Spool spool(temp.filePath("spool"));
        SecureRouter router(temp.filePath("directory"),&records,&spool);
        ChatServer server(&router);
        QVERIFY(records.ready() && spool.ready() && router.ready());
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        Panel alice(temp.filePath("alice"),true), bob(temp.filePath("bob"),true);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("chat",&alice);
        engine.load(QUrl("qrc:/Chat.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *view=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(view && view->isVisible());
        view->setProperty("signup",true);
        view->setProperty("page","login");
        shot(view,"registration","V05_EVIDENCE");
        const auto password=QStringLiteral("panel-demo-test-secret");
        alice.loginAccount("localhost",server.port(),cert+"/ca.pem","林同学","lin",password,true);
        bob.loginAccount("localhost",server.port(),cert+"/ca.pem","陈同学","chen",password,true);
        QTRY_COMPARE(alice.property("state").toString(),"online");
        QTRY_COMPARE(bob.property("state").toString(),"online");
        const auto a=alice.property("profile").toMap().value("account").toString();
        const auto b=bob.property("profile").toMap().value("account").toString();
        bob.relate(a,"request");
        QTRY_COMPARE(alice.property("requests").toList().size(),1);
        view->setProperty("page","contacts");
        alice.search("chen");
        QTRY_COMPARE(alice.property("match").toMap().value("account").toString(),b);
        shot(view,"contacts","V05_EVIDENCE");
        alice.relate(b,"accept");
        QTRY_COMPARE(alice.contacts()->rowCount(),1);
        QTRY_COMPARE(bob.contacts()->rowCount(),1);
        alice.select(b); bob.select(a);
        QTRY_COMPARE(alice.property("trust").toString(),"new");
        alice.accept(); bob.accept();
        QTRY_COMPARE(alice.property("trust").toString(),"unverified");
        QTRY_COMPARE(bob.property("trust").toString(),"unverified");
        bob.logout();
        const auto entry=[&]{auto *rows=alice.contacts(); return rows->data(rows->index(0),Qt::UserRole).toMap();};
        QTRY_VERIFY(!entry().value("online").toBool());
        view->setProperty("page","chat");
        QVERIFY(alice.send("你好！这条消息已经在服务器安全排队。"));
        const auto status=[&]{auto *rows=alice.messages(); return rows->data(rows->index(rows->rowCount()-1),Qt::UserRole).toMap().value("status").toString();};
        QTRY_COMPARE(status(),"服务器已保存 · 待送达");
        shot(view,"offline","V05_EVIDENCE");
        QVERIFY(router.sweep(QDateTime::currentSecsSinceEpoch()+Spool::lifetime+1));
        QTRY_COMPARE(status(),"服务器密文已过期");
        const auto expired=[&] {
            auto *rows=alice.messages();
            return rows->data(rows->index(rows->rowCount()-1),Qt::UserRole).toMap().value("id").toString();
        }();
        shot(view,"expired","V051_EVIDENCE");
        QVERIFY(alice.resend(expired));
        QTRY_COMPARE(status(),"服务器已保存 · 待送达");
        QVERIFY(alice.messages()->rowCount()>=2);
        alice.logout();
        QTRY_COMPARE(alice.property("state").toString(),"offline");
    }
    void identity() {
        QTemporaryDir temp;
        QCoreApplication::setOrganizationName("CipherChatTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        const auto cert=temp.filePath("certs");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        Inspector router(temp.filePath("directory"));
        ChatServer server(&router);
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        Panel alice(temp.filePath("alice")),bob(temp.filePath("bob"));
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("chat",&alice);
        engine.load(QUrl("qrc:/Chat.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *view=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(view);
        alice.login("localhost",server.port(),cert+"/ca.pem","Alice");
        bob.login("localhost",server.port(),cert+"/ca.pem","Bob");
        QTRY_COMPARE(alice.contacts()->rowCount(),1);
        QTRY_COMPARE(bob.contacts()->rowCount(),1);
        auto account=[](Panel &p){auto rows=p.contacts(); return rows->data(rows->index(0),Qt::UserRole).toMap()["account"].toString();};
        const auto to=account(alice);
        alice.select(to); bob.select(account(bob));
        QTRY_COMPARE(alice.property("trust").toString(),"new");
        QVERIFY(!alice.send("blocked"));
        alice.accept(); bob.accept();
        QTRY_COMPARE(alice.property("number").toString().size(),60);
        QTRY_COMPARE(bob.property("number").toString(),alice.property("number").toString());
        alice.verify(bob.property("number").toString());
        QTRY_COMPARE(alice.property("trust").toString(),"verified");
        QVERIFY(alice.send("今晚七点讨论课程报告。"));
        QTRY_COMPARE(bob.messages()->rowCount(),1);
        QTRY_VERIFY(alice.property("encrypted").toBool());
        auto dialog=view->findChild<QObject*>("safetyDialog");
        QVERIFY(dialog && QMetaObject::invokeMethod(dialog,"open"));
        shot(view,"number");
        QVERIFY(QMetaObject::invokeMethod(dialog,"close"));
        Device replacement(temp.filePath("different"));
        QJsonObject fake{{"name","Bob"},{"account",to},{"device",1},{"key",QString::fromLatin1(replacement.identity().data.toBase64())}};
        QVERIFY(Protocol::write(*router.clients["Alice"]->socket,{"roster",{{"devices",QJsonArray{fake}}}}));
        QTRY_COMPARE(alice.property("trust").toString(),"changed");
        QVERIFY(!alice.send("blocked"));
        shot(view,"changed");
        alice.logout(); bob.logout();
        QTRY_COMPARE(alice.property("state").toString(),"offline");
    }
};
QTEST_MAIN(PanelTest)
#include "panel.moc"
