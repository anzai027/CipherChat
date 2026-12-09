#include "panel.h"
#include "secure.h"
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
    void shot(QQuickWindow *view,const QString &name) {
        const auto dir=qEnvironmentVariable("E2EE_EVIDENCE");
        if (dir.isEmpty()) return;
        QTest::qWait(200);
        const auto image=view->grabWindow();
        QVERIFY(!image.isNull() && image.save(dir+"/"+name+".png"));
    }
private slots:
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
