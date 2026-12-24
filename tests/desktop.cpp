#include "frames.h"
#include "desktop.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QSettings>
#include <QTest>
#include <QProcess>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QTimer>

struct Window {
    Desktop chat;
    QQmlApplicationEngine engine;
    QQuickWindow *view = nullptr;
    Window() {
        engine.rootContext()->setContextProperty("chat", &chat);
        engine.load(QUrl("qrc:/Chat.qml"));
        if (!engine.rootObjects().isEmpty()) view = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    }
};

class DesktopTest : public QObject {
    Q_OBJECT
public:
    static void initMain() { configureFrames(); }
private:
    QTemporaryDir folder;
    void shot(Window &window, QString name) {
        const auto path = qEnvironmentVariable("GUI_EVIDENCE");
        if (path.isEmpty()) return;
        QImage image;
        int stable=0;
        QVERIFY(QTest::qWaitFor([&]{
            const auto frame=window.view->grabWindow();
            stable=!frame.isNull() && image==frame ? stable+1 : 0;
            image=frame;
            return stable>=3;
        }));
        QVERIFY(image.save(path + "/" + name + ".png"));
    }
    QVariantMap row(Rows *model, int index) {
        return model->data(model->index(index), Qt::UserRole).toMap();
    }
private slots:
    void conversation() {
        QElapsedTimer clock;
        clock.start();
        const auto mark=[&](const char *stage) { qInfo()<<"desktop-ms"<<stage<<clock.elapsed(); };
        auto report=qScopeGuard([&]{mark("closed");});
        mark("start");
        QCoreApplication::setOrganizationName("CipherChatTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,folder.path());
        const auto path = folder.filePath("certs");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"), {qEnvironmentVariable("CERT_SCRIPT"),path}),0);
        mark("certificates");
        ChatServer server;
        QCOMPARE(server.start(path+"/server.pem",path+"/server.key",0),QString());
        mark("local");
        // 旧版没有应用锁，按正式版相同的周期测量界面响应间隔。
        QTimer sample;
        sample.setTimerType(Qt::PreciseTimer);
        qint64 last=clock.elapsed(),longest=0;
        int ticks=0;
        connect(&sample,&QTimer::timeout,this,[&]{
            const auto now=clock.elapsed();
            longest=qMax(longest,now-last);
            last=now;
            ++ticks;
        });
        sample.start(500);
        Window alice,bob,carol;
        mark("windows");
        QVERIFY(alice.view && bob.view && carol.view);
        shot(alice,"login");
        auto login = [&](Window &w, QString name) { w.chat.login("localhost",server.port(),path+"/ca.pem",name); };
        login(alice,"Alice"); login(bob,"Bob"); login(carol,"Carol");
        QTRY_COMPARE(alice.chat.contacts()->rowCount(),2);
        mark("connected");
        alice.chat.select("Bob");
        auto body = alice.view->findChild<QQuickItem*>("composer");
        QVERIFY(body);
        alice.view->requestActivate();
        QTRY_VERIFY(body->isVisible());
        body->forceActiveFocus();
        QTRY_VERIFY(body->hasActiveFocus());
        QTest::keyClick(alice.view,Qt::Key_Return,Qt::ShiftModifier);
        QCOMPARE(body->property("text").toString(),QString("\n"));
        QCOMPARE(alice.chat.timeline()->rowCount(),0);
        body->setProperty("text","周四的设计评审几点开始？");
        QTest::keyClick(alice.view,Qt::Key_Return);
        QTRY_COMPARE(row(alice.chat.timeline(),0)["status"].toString(),QString("服务器已确认"));
        QTRY_COMPARE(row(bob.chat.contacts(),0)["unread"].toInt(),1);
        bob.chat.select("Alice");
        QCOMPARE(row(bob.chat.timeline(),0)["body"].toString(),QString("周四的设计评审几点开始？"));
        bob.chat.send("下午三点。我们先看桌面布局，再一起检查窄窗口。");
        QTRY_COMPARE(alice.chat.timeline()->rowCount(),2);
        alice.chat.send("收到，我会带上两种主题的对比。");
        QTRY_COMPARE(bob.chat.timeline()->rowCount(),3);
        mark("chat");
        shot(alice,"chat");
        alice.view->setWidth(720);
        alice.view->setProperty("night",true);
        auto longtext = QString("中文换行与窗口缩放。").repeated(24);
        bob.chat.send(longtext);
        QTRY_COMPARE(row(alice.chat.timeline(),3)["body"].toString(),longtext);
        mark("compact");
        shot(alice,"compact");
        QCOMPARE(carol.chat.timeline()->rowCount(),0);
        carol.chat.select("Alice");
        QCOMPARE(carol.chat.timeline()->rowCount(),0);
        bob.chat.logout();
        mark("logout");
        QTRY_VERIFY(!row(alice.chat.contacts(),0)["online"].toBool());
        mark("departed");
        alice.chat.send("离线检查");
        QTRY_VERIFY(row(alice.chat.timeline(),4)["status"].toString().contains("offline"));
        mark("rejected");
        bob.chat.login("localhost",server.port(),path+"/ca.pem","Alice");
        QTRY_COMPARE(bob.chat.property("notice").toString(),QString("duplicate_name"));
        shot(bob,"error");
        mark("offline");
        qInfo()<<"desktop samples"<<ticks<<"max-ms"<<qMax(longest,clock.elapsed()-last);
        alice.chat.logout(); carol.chat.logout();
        mark("stopped");
    }
};
QTEST_MAIN(DesktopTest)
#include "desktop.moc"
