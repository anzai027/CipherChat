#include "messenger.h"
#include "panel.h"
#include <QGuiApplication>
#include <QImage>
#include <QInputMethodEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSettings>
#include <QtTest>

// 只由部署人员显式运行，合成账号与日常资料隔离。
class Remote final : public QObject {
    Q_OBJECT
    const QDir dir{qEnvironmentVariable("CIPHERCHAT_CHECK")};
    const QString run=qEnvironmentVariable("CIPHERCHAT_RUN");
    const QString secret=qEnvironmentVariable("CIPHERCHAT_SECRET");
    const bool cloud=!Panel::azure().isEmpty();
    const QString host=cloud ? Panel::azure() : QStringLiteral("127.0.0.1");
    const quint16 port=cloud ? 18443 : qEnvironmentVariable("CIPHERCHAT_PORT").toUShort();
    const QString ca=cloud ? QStringLiteral(":/trust/ca.pem") : dir.filePath("cert/ca.pem");

    void login(Messenger &user, const QString &name, bool create) {
        QSignalSpy ready(&user,&Messenger::online), stopped(&user,&Messenger::stopped);
        connect(&user,&Messenger::notice,this,[](const QString &code) { qInfo()<<"notice"<<code; });
        user.loginAccount(host,port,ca,name,name+run,secret,create);
        QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty() || !stopped.isEmpty(),10000);
        if (!stopped.isEmpty()) QFAIL(qPrintable(stopped.first()[0].toString()));
        const auto status=user.security();
        QVERIFY(status.value("tls").toBool() && status.value("certificate").toBool());
        QVERIFY(user.groupsReady() && user.attachmentsReady());
    }

    void pair(Messenger &a, Messenger &b, const QString &name) {
        QSignalSpy events(&a,&Messenger::accountEvent), requests(&b,&Messenger::accountEvent);
        a.accountAction("search",{{"username",name+run}});
        auto found=[&] {
            for (const auto &event:events)
                if (event[0]=="search_result" && event[1].toJsonObject()["match"].toObject()["account"]==b.address())
                    return true;
            return false;
        };
        QTRY_VERIFY(found());
        a.accountAction("contact",{{"to",b.address()},{"action","request"}});
        auto incoming=[&] {
            for (const auto &event:requests)
                for (const auto &request:event[1].toJsonObject()["requests"].toArray()) {
                    const auto row=request.toObject();
                    if (row["incoming"].toBool() && row["account"]==a.address()) return true;
                }
            return false;
        };
        QTRY_VERIFY(incoming());
        b.accountAction("contact",{{"to",a.address()},{"action","accept"}});
        QTRY_VERIFY(a.accept(b.address()));
        QTRY_VERIFY(b.accept(a.address()));
        const auto number=a.number(b.address());
        QVERIFY(!number.isEmpty() && number==b.number(a.address()));
        QVERIFY(!a.verify(b.address(),number+"0"));
        QVERIFY(a.verify(b.address(),number));
        QVERIFY(b.verify(a.address(),number));
    }

    void download(Messenger &b,const QString &peer,const QString &id,const QString &name) {
        QSignalSpy saved(&b,&Messenger::fileComplete);
        QTemporaryDir folder(dir.filePath("download-XXXXXX"));
        QVERIFY(folder.isValid());
        const auto target=folder.filePath(name);
        QVERIFY(b.saveFile(peer,false,id,target));
        QTRY_VERIFY_WITH_TIMEOUT(!saved.isEmpty(),20000);
        QCOMPARE(saved.first()[0].toString(),"authenticated");
        QFile input(dir.filePath(name)), output(target);
        QVERIFY(input.open(QIODevice::ReadOnly) && output.open(QIODevice::ReadOnly));
        QVERIFY(input.readAll()==output.readAll());
        qInfo()<<"authenticated bytes"<<output.size();
    }

    void transfer(Messenger &a,Messenger &b,const QString &name) {
        QSignalSpy messages(&b,&Messenger::receivedMessage), sent(&a,&Messenger::fileComplete);
        QVERIFY(a.sendFile(b.address(),false,dir.filePath(name)));
        QTRY_VERIFY_WITH_TIMEOUT(!sent.isEmpty(),20000);
        QCOMPARE(sent.first()[0].toString(),"envelope_attempted");
        QTRY_VERIFY_WITH_TIMEOUT(!messages.isEmpty(),10000);
        download(b,a.address(),messages.first()[1].toString(),name);
    }

    void leave(Messenger &user) {
        QSignalSpy stopped(&user,&Messenger::stopped);
        user.logout();
        QTRY_VERIFY(!stopped.isEmpty());
        QCOMPARE(stopped.first()[0].toString(),"closed");
    }

    // 沿用旧测试资料，新账号按桌面程序的目录结构保存。
    QString device(const QString &name) const {
        const auto legacy=dir.filePath(name);
        if (!cloud || QFileInfo(legacy).isFile()) return legacy;
        return dir.filePath(name+"/azure/device.vault");
    }

    struct Window {
        Panel client;
        QQmlApplicationEngine engine;
        QQuickWindow *view=nullptr;

        explicit Window(const QString &file) : client(file,true) {
            client.bind(engine);
            engine.rootContext()->setContextProperty("reducedMotion",true);
            engine.load(QUrl("qrc:/Chat.qml"));
            view=qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
        }

        QString account() const { return client.property("profile").toMap()["account"].toString(); }
        QQuickItem *item(const QString &name,const QString &key={},QQuickItem *parent=nullptr) const {
            if (!parent) parent=view->contentItem();
            for (auto *child:parent->childItems()) {
                if (!child->isVisible()) continue;
                if (child->objectName()==name) {
                    const auto entry=child->property("entry").toMap();
                    if (key.isEmpty() || entry.value(name=="conversationRow" ? "key" : "id")==key) return child;
                }
                if (auto *found=item(name,key,child)) return found;
            }
            return nullptr;
        }

        QVariantMap last() {
            auto *rows=client.messages();
            return rows->rowCount() ? rows->data(rows->index(rows->rowCount()-1),Qt::UserRole).toMap() : QVariantMap{};
        }

        QString mark(const QString &id) const {
            auto *row=item("messageRow",id);
            auto *tick=row ? item("receipt",{},row) : nullptr;
            return tick ? tick->property("mark").toString() : QString{};
        }
    };

    void click(Window &win,const QString &name,const QString &key={}) {
        QTRY_VERIFY(win.item(name,key) && win.item(name,key)->isEnabled());
        auto *button=win.item(name,key);
        const auto point=button->mapToScene(button->boundingRect().center()).toPoint();
        QVERIFY(win.view->contentItem()->contains(point));
        QTest::mouseClick(win.view,Qt::LeftButton,{},point);
    }

    void signIn(Window &win,const QString &name) {
        QVERIFY(win.view && win.view->title()=="CipherChat · Azure");
        QVERIFY(QTest::qWaitForWindowExposed(win.view));
        auto *settings=win.view->findChild<QObject *>("connectionPreferences");
        QVERIFY(settings && settings->property("address").toString()==host);
        QCOMPARE(settings->property("number").toInt(),18443);
        QCOMPARE(win.view->property("certificate").toString(),":/trust/ca.pem");
        auto *user=win.item("username"), *password=win.item("password");
        QVERIFY(user && password && password->property("text").toString().isEmpty());
        user->setProperty("text",name+run);
        password->setProperty("text",secret);
        click(win,"join");
        QTRY_VERIFY_WITH_TIMEOUT(win.client.property("state")=="online" && !win.account().isEmpty(),10000);
        QVERIFY(password->property("text").toString().isEmpty());
    }

    void write(Window &from,Window &to,const QString &body,bool enter) {
        from.view->requestActivate();
        QTRY_VERIFY(from.client.isReading() && !to.client.isReading());
        const auto before=from.last()["id"];
        click(from,"composer");
        auto *edit=from.item("composer");
        QVERIFY(edit && edit->hasActiveFocus());
        QInputMethodEvent input;
        input.setCommitString(body);
        QCoreApplication::sendEvent(edit,&input);
        QVERIFY(edit->property("text")==body);
        if (enter) QTest::keyClick(from.view,Qt::Key_Return);
        else click(from,"sendMessage");
        QTRY_VERIFY(edit->property("text").toString().isEmpty() && from.last()["id"]!=before);
        const auto id=from.last()["id"].toString();
        QVERIFY(!id.isEmpty() && from.last()["mine"].toBool() && from.last()["body"]==body);
        QTRY_VERIFY_WITH_TIMEOUT(to.last()["id"]==id && to.item("messageRow",id),10000);
        QVERIFY(!to.last()["mine"].toBool() && to.last()["body"]==body);
        QTRY_COMPARE_WITH_TIMEOUT(from.mark(id),"double",10000);
        QVERIFY(from.last()["delivered"].toBool() && !from.last()["read"].toBool());
        to.view->requestActivate();
        QTRY_VERIFY(to.client.isReading() && !from.client.isReading());
        QTRY_COMPARE_WITH_TIMEOUT(from.mark(id),"read",10000);
        QVERIFY(from.last()["read"].toBool());
        qInfo()<<(enter ? "Enter" : "Send button")<<"matched message and body, delivered then read";
    }

private slots:
    void initTestCase() {
        QVERIFY(!qEnvironmentVariableIsEmpty("CIPHERCHAT_CHECK") && dir.exists());
        QVERIFY(QRegularExpression("^[a-f0-9]{12}$").match(run).hasMatch());
        QVERIFY(secret.size()>=24 && QFile::exists(ca) && port>0);
        QVERIFY(cloud==qEnvironmentVariableIsSet("CIPHERCHAT_PUBLIC"));
        QCoreApplication::setOrganizationName("CipherChatDeploymentTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
    }

    void exchange() {
        QVERIFY(!dir.exists("alice") && !dir.exists("bob") && !dir.exists("carol"));
        if (cloud) for (const auto &name:QStringList{"alice","bob","carol"})
            QVERIFY(dir.mkpath(name+"/azure"));
        Messenger a(device("alice"),true), b(device("bob"),true), c(device("carol"),true);
        login(a,"alice",true);
        if (QTest::currentTestFailed()) return;
        login(b,"bob",true);
        if (QTest::currentTestFailed()) return;
        login(c,"carol",true);
        if (QTest::currentTestFailed()) return;
        qInfo()<<"TLS 1.3, verified peer, registered 3 accounts";
        pair(a,b,"bob");
        if (QTest::currentTestFailed()) return;
        pair(a,c,"carol");
        if (QTest::currentTestFailed()) return;
        pair(b,c,"carol");
        if (QTest::currentTestFailed()) return;
        qInfo()<<"3 friendships, 3 matched safety numbers, incorrect numbers rejected";
        QSignalSpy received(&b,&Messenger::receivedMessage), delivered(&a,&Messenger::delivered),
            read(&a,&Messenger::read), unrelated(&c,&Messenger::receivedMessage);
        const auto text=QStringLiteral("合成数据 Signal ")+run+QString(1050,'x');
        const auto id=a.send(b.address(),text);
        QTRY_COMPARE(received.size(),1);
        QVERIFY(received.first()[1].toString()==id && received.first()[2].toString()==text);
        QTRY_VERIFY(!delivered.isEmpty() && delivered.first()[0]==id);
        b.historySeen(a.address());
        QTRY_VERIFY(!read.isEmpty() && read.first()[0]==id);
        QVERIFY(a.session(b.address()) && b.session(a.address()));
        qInfo()<<"private message, delivered, read";
        QSignalSpy ga(&a,&Messenger::groupsChanged), gb(&b,&Messenger::groupsChanged), gc(&c,&Messenger::groupsChanged);
        auto current=[](const QSignalSpy &events) {
            if (events.isEmpty()) return QJsonObject{};
            const auto rooms=events.last()[0].toJsonArray();
            return rooms.isEmpty() ? QJsonObject{} : rooms.at(0).toObject();
        };
        a.groupCreate("Cloud test",{}, {b.address(),c.address()});
        QTRY_VERIFY_WITH_TIMEOUT(current(gb)["invited"].toBool() && current(gc)["invited"].toBool(),12000);
        const auto room=current(gb)["room"].toString();
        b.groupAction(room,"accept");
        QTRY_VERIFY(current(gc)["epoch"].toInt()==4);
        c.groupAction(room,"accept");
        QTRY_VERIFY(current(ga)["members"].toArray().size()==3 && current(ga)["canSend"].toBool());
        QTRY_VERIFY(current(gb)["canSend"].toBool() && current(gc)["canSend"].toBool());
        const auto body=QStringLiteral("三人群 ")+run;
        QVERIFY(!a.sendGroup(room,body).isEmpty());
        auto content=[&](Messenger &user) {
            return user.groupHistory(room)["rows"].toList().value(0).toMap()["body"].toString();
        };
        QTRY_VERIFY_WITH_TIMEOUT(content(b)==body && content(c)==body,10000);
        qInfo()<<"group: two recipients decrypted";
        QImage image(56,36,QImage::Format_RGB32);
        image.fill(QColor(12,50,170));
        QVERIFY(image.save(dir.filePath("test.png")));
        QFile data(dir.filePath("test.bin"));
        QVERIFY(data.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(data.write(QByteArray(70000,'Q')),70000);
        data.close();
        transfer(a,b,"test.png");
        if (QTest::currentTestFailed()) return;
        transfer(a,b,"test.bin");
        if (QTest::currentTestFailed()) return;
        QVERIFY(unrelated.isEmpty());
        leave(c);
        leave(b);
        if (QTest::currentTestFailed()) return;
        QSignalSpy ack(&a,&Messenger::result);
        const auto offline=a.send(b.address(),"queued-"+run);
        auto queued=[&] {
            for (const auto &row:ack)
                if (row[0]==offline && row[1].toBool() && row[2]=="queued") return true;
            return false;
        };
        QTRY_VERIFY(queued());
        leave(a);
        qInfo()<<"offline envelope queued, all clients logged out";
    }

    void resume() {
        QVERIFY(dir.exists("alice") && dir.exists("bob"));
        Messenger b(device("bob"),true);
        QSignalSpy messages(&b,&Messenger::receivedMessage);
        login(b,"bob",false);
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY_WITH_TIMEOUT(!messages.isEmpty(),10000);
        QVERIFY(messages.first()[2].toString()=="queued-"+run);
        const auto owner=messages.first()[0].toString();
        QTRY_VERIFY(b.trust(owner)=="verified");
        qInfo()<<"received queued message before sender login, verification retained";
        leave(b);
    }

    void restored() {
        QVERIFY(dir.exists("alice") && dir.exists("bob"));
        Messenger a(device("alice"),true), b(device("bob"),true);
        login(b,"bob",false);
        if (QTest::currentTestFailed()) return;
        for (const auto &name:QStringList{"test.png","test.bin"}) {
            const auto rows=b.historyPage(a.address(),0,name)["rows"].toList();
            QCOMPARE(rows.size(),1);
            download(b,a.address(),rows.first().toMap()["id"].toString(),name);
            if (QTest::currentTestFailed()) return;
        }
        leave(b);
    }

    void chat() {
        QVERIFY(cloud && QFile::exists(device("bob")) && QFile::exists(device("carol")));
        Window bob(device("bob")), carol(device("carol"));
        signIn(bob,"bob");
        if (QTest::currentTestFailed()) return;
        signIn(carol,"carol");
        if (QTest::currentTestFailed()) return;
        QVERIFY(bob.account()!=carol.account());
        for (auto *win:{&bob,&carol}) {
            const auto peer=win==&bob ? carol.account() : bob.account();
            click(*win,"conversationRow","p/"+peer);
            if (QTest::currentTestFailed()) return;
            QTRY_VERIFY(win->client.property("peer")==peer && win->client.property("trust")=="verified");
            QVERIFY(!win->client.property("groupSelected").toBool());
        }
        write(bob,carol,"晚上一起去图书馆吗？",true);
        if (QTest::currentTestFailed()) return;
        write(carol,bob,"好呀！\n我们七点在门口见。",false);
        if (QTest::currentTestFailed()) return;
        const auto time=QDateTime::currentDateTimeUtc().toString("yyyyMMdd-hhmmss-zzz");
        for (auto *win:{&bob,&carol}) {
            QVERIFY(win->client.property("state")=="online" && !win->item("password"));
            const auto name=win==&bob ? "bob-" : "carol-";
            QVERIFY(win->view->grabWindow().save(dir.filePath(name+time+".png")));
        }
        bob.client.logout();
        carol.client.logout();
        QTRY_VERIFY(bob.client.property("state")=="offline" && carol.client.property("state")=="offline");
    }

    void desktop() {
        QVERIFY(cloud && dir.exists("alice"));
        const bool restored=QFile::exists(device("alice")+".connection.ini");
        Panel client(device("alice"),true);
        QQmlApplicationEngine engine;
        client.bind(engine);
        engine.rootContext()->setContextProperty("reducedMotion",true);
        engine.load(QUrl("qrc:/Chat.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *view=engine.rootObjects().first();
        auto find=[&](const char *name){return view->findChild<QObject*>(name);};
        QVERIFY(find("username") && find("password") && find("join") && find("connectionPreferences"));
        QCOMPARE(view->property("certificate").toString(),":/trust/ca.pem");
        QVERIFY(find("connectionPreferences")->property("address").toString()==host);
        QCOMPARE(find("connectionPreferences")->property("number").toInt(),18443);
        QVERIFY(find("password")->property("text").toString().isEmpty());
        auto *settings=find("connectionPreferences");
        QCOMPARE(view->property("title").toString(),"CipherChat · Azure");
        settings->setProperty("address","127.0.0.1");
        QCOMPARE(view->property("title").toString(),"CipherChat · 自定义连接");
        settings->setProperty("address",host);
        settings->setProperty("number",8443);
        QVERIFY(!view->property("preset").toBool());
        settings->setProperty("number",18443);
        settings->setProperty("mode","custom");
        QVERIFY(!view->property("preset").toBool());
        QVERIFY(QMetaObject::invokeMethod(view,"advanced"));
        QTRY_VERIFY(find("connection")->property("opened").toBool());
        QVERIFY(find("defaults")->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(find("defaults"),"clicked"));
        QTRY_VERIFY(find("apply")->property("enabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(find("apply"),"clicked"));
        QTRY_VERIFY(!find("connection")->property("visible").toBool());
        QVERIFY(view->property("preset").toBool() && settings->property("address")==host);
        QCOMPARE(view->property("certificate").toString(),":/trust/ca.pem");
        const auto user="alice"+run;
        if (restored) QVERIFY(find("username")->property("text").toString()==user);
        qInfo()<<"restored preferences"<<restored;
        find("username")->setProperty("text",user);
        find("password")->setProperty("text",secret);
        QVERIFY(QMetaObject::invokeMethod(find("join"),"clicked"));
        QTRY_COMPARE_WITH_TIMEOUT(client.property("state").toString(),"online",10000);
        QVERIFY(find("password")->property("text").toString().isEmpty());
        QVERIFY(view->setProperty("page","settings"));
        QTRY_VERIFY(client.property("security").toMap()["certificate"].toBool());
        QVERIFY(client.property("security").toMap()["tls"].toBool());
        QVERIFY(client.property("security").toMap()["archive"].toBool());
        client.logout();
        QTRY_COMPARE(client.property("state").toString(),"offline");
        QFile ini(device("alice")+".connection.ini");
        QVERIFY(ini.open(QIODevice::ReadOnly));
        const auto bytes=ini.readAll();
        QVERIFY(bytes.contains(user.toUtf8()) && !bytes.contains(secret.toUtf8()));
    }
};

QTEST_MAIN(Remote)
#include "remote.moc"
