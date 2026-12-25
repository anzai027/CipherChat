#include "frames.h"
#include "panel.h"
#include "guard.h"
#include "accounts.h"
#include "secure.h"
#include "spool.h"
#include "groupledger.h"
#include "blobstore.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickItem>
#include <QPainter>
#include <QTemporaryDir>
#include <QResource>
#include <QtTest>
#ifdef Q_OS_WIN
#include <windows.h>
#include <future>
#endif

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
public:
    static void initMain() { configureFrames(); }
private:
    void shot(QQuickWindow *view,const QString &name,const char *variable="E2EE_EVIDENCE") {
        const auto dir=qEnvironmentVariable(variable);
        if (dir.isEmpty()) return;
        QImage image;
        int stable=0;
        QVERIFY(QTest::qWaitFor([&]{
            const auto next=view->grabWindow();
            stable=!next.isNull() && next==image ? stable+1 : 0;
            image=next;
            return stable>=3;
        },3000));
        QVERIFY(!image.isNull() && image.save(dir+"/"+name+".png"));
    }
private slots:
    void init() {
        QTest::failOnWarning(QRegularExpression("Binding loop detected"));
    }
    void localLock() {
        QCoreApplication::setOrganizationName("CipherChatTests");
        QTemporaryDir temp;
        Panel panel(temp.filePath("isolated"),true);
        panel.setReading(true);
        panel.suspend();
        panel.setReading(true);
        QVERIFY(!panel.isReading());
        const auto path=temp.filePath("privacy");
        const auto key=QUuid::createUuid().toString();
        {
            Guard gate(path);
            QVERIFY(!gate.locked());
            QVERIFY(!gate.configure({},"short",1,false));
            QVERIFY(gate.configure({},key,1,false));
            QVERIFY(gate.enabled());
            QSignalSpy transitions(&gate,&Guard::switched);
            MSG msg{};
            msg.message=WM_WTSSESSION_CHANGE;
            msg.wParam=WTS_SESSION_LOCK;
            gate.nativeEventFilter({},&msg,nullptr);
            gate.lock();
            QCOMPARE(transitions.size(),1);
            QVERIFY(!gate.configure(key,{},0,true));
            QVERIFY(!gate.unlock("wrong"));
            QVERIFY(gate.unlock(key));
            msg.message=WM_POWERBROADCAST;
            msg.wParam=PBT_APMRESUMEAUTOMATIC;
            gate.nativeEventFilter({},&msg,nullptr);
            QVERIFY(gate.locked());
        }
        {
            Guard gate(path);
            QVERIFY(gate.locked());
            QQmlApplicationEngine view;
            view.rootContext()->setContextProperty("guard",&gate);
            view.load(QUrl("qrc:/Lock.qml"));
            QVERIFY(!view.rootObjects().isEmpty());
            auto *window=qobject_cast<QQuickWindow *>(view.rootObjects().first());
            QVERIFY(window);
            shot(window,"locked");
            window->setProperty("night",true);
            shot(window,"locked-dark");
            window->setProperty("night",false);
            QVERIFY(!gate.unlock("invalid"));
            shot(window,"locked-error");
            QVERIFY(gate.unlock(key));
            QVERIFY(gate.configure(key,key+"x",15,false));
            gate.lock();
            QVERIFY(!gate.unlock(key));
            QVERIFY(gate.unlock(key+"x"));
            QVERIFY(gate.configure(key+"x",{},0,true));
            QVERIFY(!gate.enabled());
            QVERIFY(gate.configure({},key,5,false));
            gate.lock();
            for (int i=0;i<3;++i) QVERIFY(!gate.unlock("wrong"));
            QVERIFY(!gate.unlock(key));
        }
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains(key.toUtf8()));
        file.close();
        QVERIFY(file.resize(2));
        Guard broken(path);
        QVERIFY(broken.locked());
        QVERIFY(!broken.unlock(key));
    }
    void incremental() {
        Rows rows;
        QSignalSpy resets(&rows,&Rows::modelReset);
        QList<QVariantMap> items;
        for (int i=0;i<400;++i) items.append({{"key",QString::number(i)}});
        rows.reconcile(items);
        QPersistentModelIndex index(rows.index(399));
        items.move(399,0);
        rows.reconcile(items);
        QCOMPARE(index.row(),0);
        QCOMPARE(resets.size(),0);
    }
    void drops() {
        QTemporaryDir dir;
        Panel panel(dir.path(),true);
        QVERIFY(panel.destination().isEmpty());
        QVERIFY(!panel.checkFiles({QUrl::fromLocalFile(dir.path())}).isEmpty());
        QVERIFY(!panel.checkFiles({QUrl("https://example.invalid/")}).isEmpty());
        QFile file(dir.filePath("sample.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        auto url=QUrl::fromLocalFile(file.fileName());
        QVERIFY(panel.checkFiles({url,url}).isEmpty());
        QVERIFY(file.resize(104857601));
        QVERIFY(!panel.checkFiles({url}).isEmpty());
    }
    void filenames() {
        QTemporaryDir dir;
        Panel panel(dir.path(),true);
        for (QString name : {"a.txt","图片 #1.png","README","a.tar.gz","中文 + ①.pdf"}) {
            auto info=panel.suggestion(name);
            QCOMPARE(info["url"].toUrl().fileName(),name);
            QCOMPARE(info["suffix"].toString(),QFileInfo(name).suffix());
        }
        for (QString name : {"../a","NUL.png","a:stream","x.","CON"}) QVERIFY(panel.suggestion(name).isEmpty());
    }

    void group() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QCoreApplication::setOrganizationName("CipherChatGroupTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        const auto cert=temp.filePath("cert"), path=temp.filePath("accounts.sqlite");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        Accounts accounts(path);
        Spool spool(path);
        GroupLedger groups(path);
        BlobStore blobs(temp.path());
        SecureRouter router(path,&accounts,&spool,&groups,&blobs);
        ChatServer server(&router);
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString{});
        Panel alice(temp.filePath("alice"),true), bob(temp.filePath("bob"),true), carol(temp.filePath("carol"),true);
        Guard gate(temp.filePath("panel.guard"));
        QVERIFY(gate.configure({},QUuid::createUuid().toString(),5,false));
        QQmlApplicationEngine first, second, third;
        second.rootContext()->setContextProperty("guard",&gate);
        auto window=[](QQmlApplicationEngine &engine,Panel &panel) {
            panel.bind(engine);
            engine.load(QUrl("qrc:/Chat.qml"));
            return engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        };
        auto *a=window(first,alice), *b=window(second,bob), *c=window(third,carol);
        QVERIFY(a && b && c);
        const auto password=QStringLiteral("group-ui-synthetic-test");
        alice.loginAccount("localhost",server.port(),cert+"/ca.pem","林同学","alice",password,true);
        bob.loginAccount("localhost",server.port(),cert+"/ca.pem","陈同学","bob",password,true);
        carol.loginAccount("localhost",server.port(),cert+"/ca.pem","周同学","carol",password,true);
        const auto id=[](const Panel &panel){ return panel.property("profile").toMap().value("account").toString(); };
        for (const auto *panel : {&alice,&bob,&carol}) QTRY_COMPARE(panel->property("state").toString(),"online");
        const auto bind=[&](Panel &from,Panel &to) {
            from.relate(id(to),"request");
            QTRY_COMPARE(to.property("requests").toList().size(),1);
            to.relate(id(from),"accept");
            QTRY_VERIFY(accounts.friends(QUuid(id(from)),QUuid(id(to))));
            from.select(id(to)); to.select(id(from));
            QTRY_COMPARE(from.contact().value("account").toString(),id(to));
            QTRY_COMPARE(to.contact().value("account").toString(),id(from));
            from.accept(); to.accept();
            QTRY_VERIFY(!from.property("number").toString().isEmpty());
            QTRY_COMPARE(from.property("number"),to.property("number"));
            from.verify(from.property("number").toString()); to.verify(to.property("number").toString());
            QTRY_COMPARE(from.property("trust").toString(),"verified");
            QTRY_COMPARE(to.property("trust").toString(),"verified");
        };
        bind(alice,bob); bind(alice,carol); bind(bob,carol);
        const auto row=[](const Panel &panel) { return panel.groups().value(0).toMap(); };
        alice.createGroup("课程项目讨论",qEnvironmentVariableIsSet("CIPHERCHAT_MOSAIC") ? "" : "课",{id(bob),id(carol)});
        QTRY_COMPARE(row(bob).value("invited").toBool(),true);
        QTRY_COMPARE(row(carol).value("invited").toBool(),true);
        const auto room=row(alice).value("room").toString();
        QVERIFY(!room.isEmpty());
        bob.selectGroup(room); carol.selectGroup(room);
        shot(b,"group-invitation","V060_EVIDENCE");
        bob.groupAction("accept");
        QTRY_COMPARE(row(bob).value("joined").toBool(),true);
        QTRY_COMPARE(row(carol).value("epoch"),row(bob).value("epoch"));
        carol.groupAction("accept");
        QTRY_COMPARE(row(alice).value("members").toList().size(),3);
        alice.selectGroup(room);
        a->requestActivate();
        auto *composer=a->findChild<QObject*>("composer");
        auto *button=a->findChild<QQuickItem*>("sendMessage");
        QVERIFY(composer);
        QVERIFY(button);
        const auto body=QStringLiteral("今晚一起核对群聊验收？🔒\n我会先检查三端的送达详情。");
        composer->setProperty("text",body);
        QSignalSpy sent(&alice,&Panel::groupSent);
        QTRY_VERIFY(alice.group().value("canSend").toBool());
        QTRY_VERIFY(button->isVisible() && button->isEnabled());
        const auto center=button->mapToScene(QPointF(button->width()/2,button->height()/2)).toPoint();
        QTest::mouseClick(a,Qt::LeftButton,Qt::NoModifier,center);
        QTRY_COMPARE(sent.size(),1);
        QCOMPARE(sent.first().last().toBool(),true);
        for (auto *panel : {&alice,&bob,&carol}) QTRY_COMPARE(panel->messages()->rowCount(),1);
        const auto entry=[](Panel &panel){ auto *rows=panel.messages(); return rows->data(rows->index(0),Qt::UserRole).toMap(); };
        QCOMPARE(entry(bob).value("body").toString(),body);
        QCOMPARE(entry(carol).value("body").toString(),body);
        QTRY_VERIFY(entry(alice).value("status").toString().contains("2/2 已解密"));
        QVERIFY(QStringList({"double","read"}).contains(entry(alice).value("mark").toString()));
        QTRY_COMPARE(alice.conversations()->rowCount(),3);
        alice.filter("课程项目");
        QCOMPARE(alice.conversations()->rowCount(),1);
        auto inbox=alice.conversations();
        QTRY_VERIFY(inbox->data(inbox->index(0),Qt::UserRole).toMap()["preview"].toString().contains("今晚"));
        alice.filter({});
        shot(a,"group-chat","V060_EVIDENCE");
        auto *timeline=a->findChild<QQuickItem*>("conversationMessages");
        QVERIFY(timeline);
        auto rowItem=[timeline]() -> QQuickItem* {
            for (auto *item:timeline->property("contentItem").value<QQuickItem*>()->childItems())
                if (item->objectName()=="messageRow") return item;
            return nullptr;
        };
        QTRY_VERIFY(rowItem());
        auto *bubble=rowItem()->findChild<QQuickItem*>("messageBubble");
        QVERIFY(bubble);
        QTRY_VERIFY(bubble->mapToItem(timeline,QPointF()).y()>=0);
        QTRY_VERIFY(bubble->mapToItem(timeline,QPointF(0,bubble->height())).y()<=timeline->height()+1);
        const auto point=bubble->mapToScene(QPointF(8,8)).toPoint();
        QContextMenuEvent request(QContextMenuEvent::Mouse,point,a->mapToGlobal(point));
        QCoreApplication::sendEvent(a,&request);
        auto *menu=bubble->findChild<QObject*>("messageMenu");
        QVERIFY(menu);
        QTRY_VERIFY(menu->property("opened").toBool());
        shot(a,"message-menu","V060_EVIDENCE");
        QTest::keyClick(a,Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        a->requestActivate();
        QTRY_VERIFY(a->isActive());
        rowItem()->forceActiveFocus();
        QTRY_VERIFY(rowItem()->hasActiveFocus());
        QTest::keyClick(a,Qt::Key_F10,Qt::ShiftModifier);
        QTRY_VERIFY(menu->property("opened").toBool());
        auto *reply=menu->findChild<QQuickItem*>("chooseReply");
        QVERIFY(reply && reply->isVisible() && reply->isEnabled());
        // 悬停可能已选中菜单项，按实际位置用键盘回到第一项。
        const int index=menu->property("currentIndex").toInt();
        if (index<0) QTest::keyClick(a,Qt::Key_Down);
        for (int i=0;i<index && !reply->hasActiveFocus();++i) QTest::keyClick(a,Qt::Key_Up);
        QTRY_VERIFY(reply->hasActiveFocus());
        QCOMPARE(menu->property("currentIndex").toInt(),0);
        QTest::keyClick(a,Qt::Key_Return);
        QTRY_COMPARE(alice.property("quote").toString(),body.left(70));
        alice.quoteMessage({},{});

        auto *delivery=a->findChild<QObject *>("delivery");
        QVERIFY(delivery && !delivery->property("visible").toBool());
        QTRY_VERIFY(!menu->property("visible").toBool());
        QContextMenuEvent more(QContextMenuEvent::Mouse,point,a->mapToGlobal(point));
        QCoreApplication::sendEvent(a,&more);
        QTRY_VERIFY(menu->property("opened").toBool());
        auto *action=menu->findChild<QQuickItem *>("openMessageInfo");
        QVERIFY(action && action->isVisible());
        QTest::mouseClick(a,Qt::LeftButton,{},action->mapToScene(action->boundingRect().center()).toPoint());
        QTRY_VERIFY(delivery->property("opened").toBool());
        QTRY_COMPARE(alice.property("targetDetails").toList().size(),2);
        QVERIFY(!alice.property("messageInfo").toMap().value("sent").toString().isEmpty());
        for (const auto &value:alice.property("targetDetails").toList()) {
            const auto person=value.toMap();
            QVERIFY(person.value("rank").toInt()<=1);
            QVERIFY(person.value("name")!=person.value("account"));
        }
        shot(a,"group-deliveries","V060_EVIDENCE");
        QVERIFY(QMetaObject::invokeMethod(delivery,"close"));
        QTRY_VERIFY(alice.property("targetDetails").toList().isEmpty());
        c->setProperty("night",true);
        c->setWidth(740);
        shot(c,"group-compact-dark","V060_EVIDENCE");

        const auto source=temp.filePath(QStringLiteral("课程封面.png")), saved=temp.filePath("saved.png");
        QImage illustration(640,400,QImage::Format_RGB32);
        illustration.fill(QColor("#103c38"));
        {
            QPainter painter(&illustration);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setBrush(QColor("#a5e5c3"));
            painter.setPen(Qt::NoPen);
            painter.drawRoundedRect(QRectF(72,56,496,288),28,28);
            painter.setPen(QColor("#103c38"));
            painter.setFont(QFont("Microsoft YaHei UI",30,QFont::Bold));
            painter.drawText(QRect(72,56,496,288),Qt::AlignCenter,QStringLiteral("CipherChat\n课程项目"));
        }
        QVERIFY(illustration.save(source));
        QTRY_VERIFY(alice.property("attachments").toBool());
        alice.sendFile(QUrl::fromLocalFile(source));
        QVERIFY(alice.property("fileBusy").toBool() && !alice.fileElsewhere());
        QCOMPARE(alice.property("fraction").toDouble(),-1.0);
        QTRY_COMPARE_WITH_TIMEOUT(bob.messages()->rowCount(),2,15000);
        const auto last=[](Panel &panel){
            auto *rows=panel.messages();
            return rows->data(rows->index(rows->rowCount()-1),Qt::UserRole).toMap();
        };
        QTRY_VERIFY(last(bob).value("file").toBool());
        QCOMPARE(last(bob).value("body").toString(),QStringLiteral("课程封面.png"));
        QVERIFY(last(bob).value("fileSource").toString().isEmpty());
        QTRY_VERIFY(last(alice).value("fileLocal").toBool());
        QVERIFY(!last(alice).value("fileVerified").toBool());
        QVERIFY(last(alice).value("fileSource").toString().startsWith("image://saved/"));
        shot(a,"group-photo-sent","V060_EVIDENCE");
#ifdef Q_OS_WIN
        if (qEnvironmentVariableIsSet("CIPHERCHAT_NATIVE")) {
            auto *dialog=b->findChild<QObject*>("exportDialog");
            QVERIFY(dialog);
            auto watcher=std::async(std::launch::async,[]{
                QElapsedTimer clock;
                clock.start();
                bool found=false;
                while (clock.elapsed()<10000) {
                    auto window=FindWindowW(L"#32770",L"另存为 · 保存的文件不受聊天加密保护");
                    DWORD process=0;
                    if (window && GetWindowThreadProcessId(window,&process) && process==GetCurrentProcessId()) {
                        EnumChildWindows(window,[](HWND control,LPARAM result)->BOOL {
                            wchar_t kind[64]{};
                            GetClassNameW(control,kind,64);
                            if (wcscmp(kind,L"Edit")!=0) return TRUE;
                            wchar_t value[512]{};
                            SendMessageW(control,WM_GETTEXT,512,reinterpret_cast<LPARAM>(value));
                            if (QString::fromWCharArray(value)=="课程封面.png") *reinterpret_cast<bool*>(result)=true;
                            return TRUE;
                        },reinterpret_cast<LPARAM>(&found));
                        if (found || clock.elapsed()>8000) {
                            PostMessageW(window,WM_CLOSE,0,0);
                            return found;
                        }
                    }
                    QThread::msleep(50);
                }
                return false;
            });
            QVERIFY(QMetaObject::invokeMethod(dialog,"suggest",Q_ARG(QVariant,QVariant(last(bob)))));
            QTRY_VERIFY_WITH_TIMEOUT(watcher.wait_for(std::chrono::seconds(0))==std::future_status::ready,12000);
            QVERIFY(watcher.get());
        }
#endif
        bob.saveFile(last(bob).value("id").toString(),QUrl::fromLocalFile(saved));
        QVERIFY(bob.property("fileBusy").toBool() && !bob.fileElsewhere());
        QCOMPARE(bob.property("fraction").toDouble(),-1.0);
        QTRY_VERIFY_WITH_TIMEOUT(last(bob).value("fileVerified").toBool(),15000);
        QVERIFY(last(bob).value("filePreview").toString().startsWith("data:image/png;base64,"));
        QVERIFY(last(bob).value("fileSource").toString().startsWith("image://saved/"));
        QFile actual(saved), original(source);
        QVERIFY(actual.open(QIODevice::ReadOnly));
        QVERIFY(original.open(QIODevice::ReadOnly));
        QCOMPARE(actual.readAll(),original.readAll());
        auto *stream=b->findChild<QObject*>("conversationMessages");
        if (stream) QMetaObject::invokeMethod(stream,"positionViewAtEnd");
        shot(b,"group-attachment","V061_EVIDENCE");
        auto *members=b->findChild<QObject*>("members");
        QVERIFY(members);
        QSignalSpy opened(members,SIGNAL(opened()));
        QSignalSpy closed(members,SIGNAL(closed()));
        QVERIFY(QMetaObject::invokeMethod(members,"open"));
        QTRY_COMPARE(opened.size(),1);
        shot(b,"members","V061_EVIDENCE");
        QVERIFY(QMetaObject::invokeMethod(members,"close"));
        QTRY_COMPARE(closed.size(),1);
        b->setProperty("page","settings");
        QTRY_VERIFY(bob.property("security").toMap().value("certificate").toBool());
        QVERIFY(bob.property("security").toMap().value("tls").toBool());
        QVERIFY(bob.property("security").toMap().value("archive").toBool());
        shot(b,"preferences","V061_EVIDENCE");
        b->setProperty("securityOpen",true);
        shot(b,"security","V061_EVIDENCE");
        auto *settings=b->findChild<QObject *>("settings");
        auto *advanced=b->findChild<QObject *>("advancedLink");
        QVERIFY(settings && advanced);
        QVERIFY(QMetaObject::invokeMethod(advanced,"clicked"));
        QTRY_COMPARE(settings->property("section").toString(),"advanced");
        QVERIFY(!settings->property("reveal").toBool());
        shot(b,"security-advanced","V061_EVIDENCE");
        QVERIFY(QMetaObject::invokeMethod(b->findChild<QObject *>("backSafety"),"clicked"));
        QTRY_COMPARE(settings->property("section").toString(),"safety");
        b->setProperty("night",true);
        b->setWidth(740);
        shot(b,"security-dark","V061_EVIDENCE");
        b->setProperty("night",false);
        b->setProperty("page","servers");
        QTRY_COMPARE(settings->property("section").toString(),"devices");
        shot(b,"server","V061_EVIDENCE");
        b->setProperty("page","chat");
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(source),QUrl::fromLocalFile(saved)});
        QDragEnterEvent enter(QPoint(15,25),Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(b,&enter);
        QVERIFY(enter.isAccepted());
        shot(b,"drag","V061_EVIDENCE");
        QDragLeaveEvent leave;
        QCoreApplication::sendEvent(b,&leave);
        const auto old=bob.destination();
        QVERIFY(!old.isEmpty());
        bob.select(id(alice));
        bob.submitFiles(data.urls(),old);
        QVERIFY(!bob.property("fileBusy").toBool());
        QVERIFY(bob.property("fileStatus").toString().contains("变化"));
        QTRY_VERIFY(!bob.destination().isEmpty());
        alice.select(id(bob));
        bob.submitFiles(data.urls(),bob.destination());
        QTRY_COMPARE_WITH_TIMEOUT(alice.messages()->rowCount(),2,15000);
        QCOMPARE(last(alice).value("body").toString(),QStringLiteral("saved.png"));
        QTRY_VERIFY(!bob.property("fileBusy").toBool());
        auto top=[&] { return inbox->data(inbox->index(0),Qt::UserRole).toMap(); };
        QTRY_COMPARE(top().value("account").toString(),id(bob));
        QVERIFY(top().value("preview").toString().startsWith("[图片]"));
        alice.setReading(true);
        QTRY_COMPARE(last(bob).value("mark").toString(),"read");
        QVERIFY(last(bob).value("fileLocal").toBool());
        QVERIFY(!last(bob).value("fileVerified").toBool());
        QVERIFY(last(alice).value("fileSource").toString().isEmpty());
        alice.selectGroup(room);
        alice.settings(true,true);
        QTRY_COMPARE(top().value("room").toString(),room);
        QVERIFY(top().value("pinned").toBool());
        QVERIFY(top().value("muted").toBool());
        QVERIFY(top().value("selected").toBool());
        bob.selectGroup(room);
        bob.suspend();
        bob.setReading(true);
        QVERIFY(!bob.isReading());
        QSignalSpy banners(&bob,&Panel::banner);
        const auto body2=QStringLiteral("locked synthetic receipt");
        QTRY_VERIFY(alice.group().value("canSend").toBool());
        QSignalSpy locked(&alice,&Panel::groupSent);
        alice.send(body2);
        QTRY_COMPARE(locked.size(),1);
        QCOMPARE(locked.first().last().toBool(),true);
        QTRY_COMPARE(last(bob).value("body").toString(),body2);
        QTRY_VERIFY(last(alice).value("status").toString().contains("2/2 已解密"));
        const auto deliveries=last(alice).value("targets").toList();
        bool found=false;
        for (const auto &target : deliveries) {
            const auto item=target.toMap();
            if (item.value("account")==id(bob)) {
                found=true;
                QCOMPARE(item.value("progress").toInt(),2);
            }
        }
        QVERIFY(found);
        QCOMPARE(banners.size(),0);
        // 右键操作另一条会话不改变当前阅读对象。
        carol.select(id(bob));
        carol.setReading(false);
        alice.select(id(carol));
        QTRY_COMPARE(alice.property("trust").toString(),"verified");
        QVERIFY(alice.send(QStringLiteral("单独标记已读的测试消息")));
        const auto other=[&] {
            auto *model=carol.conversations();
            for (int i=0;i<model->rowCount();++i) {
                const auto item=model->data(model->index(i),Qt::UserRole).toMap();
                if (item.value("key")=="p/"+id(alice)) return item;
            }
            return QVariantMap{};
        };
        QTRY_COMPARE(other().value("unread").toInt(),1);
        QTRY_COMPARE(last(alice).value("mark").toString(),"double");
        carol.markRead("p/"+id(alice));
        QTRY_COMPARE(other().value("unread").toInt(),0);
        QTRY_COMPARE(last(alice).value("mark").toString(),"read");
        QCOMPARE(carol.property("peer").toString(),id(bob));
        QVERIFY(!other().value("preview").toString().isEmpty());
        carol.clearConversation("p/"+id(alice));
        QTRY_VERIFY(other().value("preview").toString().isEmpty());
        QCOMPARE(carol.property("peer").toString(),id(bob));
    }
    void connections() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto cert=temp.filePath("certs");
        const auto other=temp.filePath("other");
        for (auto path:{cert,other})
            QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),path}),0);
        Accounts records(temp.filePath("accounts"));
        Spool spool(temp.filePath("spool"));
        SecureRouter router(temp.filePath("directory"),&records,&spool);
        ChatServer server(&router);
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        const auto path=temp.filePath("device");
        const auto password=QUuid::createUuid().toString();
        {
            Panel client(path,true);
            QQmlApplicationEngine engine;
            client.bind(engine);
            engine.load(QUrl("qrc:/Chat.qml"));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *view=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            QVERIFY(view);
            auto find=[&](const char *name){return view->findChild<QObject*>(name);};
            for (auto key:{"join","connection","address","port","custom","path","apply","username","password","nickname"})
                QVERIFY2(find(key),key);
            QVERIFY(view->property("certificate").toString().isEmpty());
            QVERIFY(QMetaObject::invokeMethod(find("join"),"clicked"));
            QTRY_VERIFY(find("connection")->property("visible").toBool());
            QVERIFY(find("address")->property("text").toString().isEmpty());
            QVERIFY(!find("custom")->property("visible").toBool());
            QVERIFY(!find("defaults")->property("visible").toBool());
            QVERIFY(!find("apply")->property("enabled").toBool());
            find("address")->setProperty("text","");
            shot(view,"advanced","V061_EVIDENCE");
            find("address")->setProperty("text","localhost");
            find("port")->setProperty("text",QString::number(server.port()));
            find("custom")->setProperty("checked",true);
            find("path")->setProperty("text",cert+"/ca.pem");
            QVERIFY(QMetaObject::invokeMethod(find("apply"),"clicked"));
            QTRY_COMPARE(view->property("certificate").toString(),cert+"/ca.pem");
            QTRY_VERIFY(!find("connection")->property("visible").toBool());
            QVERIFY(find("password")->property("visible").toBool());
            shot(view,"login-ready","V061_EVIDENCE");
            view->setProperty("signup",true);
            shot(view,"register-ready","V061_EVIDENCE");
            find("nickname")->setProperty("text","示例");
            find("username")->setProperty("text","demo");
            find("password")->setProperty("text",password);
            QVERIFY(QMetaObject::invokeMethod(find("join"),"clicked"));
            QTRY_COMPARE(client.property("state").toString(),"online");
            QTRY_COMPARE(client.property("profile").toMap().value("username").toString(),"demo");
            client.logout();
            QTRY_COMPARE(client.property("state").toString(),"offline");
        }
        QFile ini(path+".connection.ini");
        QVERIFY(ini.open(QIODevice::ReadOnly));
        QVERIFY(!ini.readAll().contains(password.toUtf8()));
        ini.close();
        {
            Panel client(path,true);
            QQmlApplicationEngine engine;
            client.bind(engine);
            engine.load(QUrl("qrc:/Chat.qml"));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *view=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto find=[&](const char *name){return view->findChild<QObject*>(name);};
            QCOMPARE(view->property("certificate").toString(),cert+"/ca.pem");
            QCOMPARE(find("username")->property("text").toString(),"demo");
            QVERIFY(find("password")->property("text").toString().isEmpty());
            QVERIFY(QMetaObject::invokeMethod(view,"advanced"));
            QCOMPARE(find("address")->property("text").toString(),"localhost");
            QCOMPARE(find("port")->property("text").toString(),QString::number(server.port()));
            QVERIFY(QMetaObject::invokeMethod(find("defaults"),"clicked"));
            QVERIFY(QMetaObject::invokeMethod(find("apply"),"clicked"));
            QVERIFY(view->property("certificate").toString().isEmpty());
            QCOMPARE(find("address")->property("text").toString(),"127.0.0.1");
            QCOMPARE(find("port")->property("text").toString(),"8443");
            client.loginAccount("localhost",server.port(),cert+"/missing.pem",{},"demo",password,false);
            QTRY_COMPARE(client.property("notice").toString(),"invalid_ca");
            QVERIFY(client.problem().contains("证书"));
            shot(view,"missing-certificate","V061_EVIDENCE");
            client.loginAccount("localhost",server.port(),other+"/ca.pem",{},"demo",password,false);
            QTRY_COMPARE(client.property("state").toString(),"offline");
            QVERIFY(!client.property("notice").toString().isEmpty());
            QVERIFY(client.property("notice").toString()!="connection_timeout");
            QCOMPARE(client.property("notice").toString(),QStringLiteral("certificate_rejected"));
            QVERIFY(client.problem().contains("证书验证失败"));
        }
        const auto expired=cert+"/expired.pem";
        QCOMPARE(QProcess::execute("openssl",{"x509","-req","-in",cert+"/server.csr",
            "-CA",cert+"/ca.pem","-CAkey",cert+"/ca.key","-set_serial","34",
            "-extfile",cert+"/server.ext","-not_before","20200101000000Z",
            "-not_after","20200102000000Z","-out",expired}),0);
        ChatServer old(&router);
        QCOMPARE(old.start(expired,cert+"/server.key",0),QString());
        QFile manifest(temp.filePath("test.qrc"));
        QVERIFY(manifest.open(QIODevice::WriteOnly));
        manifest.write(R"(<RCC><qresource prefix="/trust"><file alias="ca.pem">certs/ca.pem</file></qresource></RCC>)");
        manifest.close();
        const auto file=temp.filePath("test.rcc");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("TEST_RCC"),{"--binary",manifest.fileName(),"-o",file}),0);
        QVERIFY(QResource::registerResource(file));
        {
            Panel client(path,true);
            QVERIFY(client.bundled());
            QQmlApplicationEngine engine;
            client.bind(engine);
            engine.load(QUrl("qrc:/Chat.qml"));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *view=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            QCOMPARE(view->property("certificate").toString(),":/trust/ca.pem");
            shot(view,"restored","V061_EVIDENCE");
            client.loginAccount("127.0.0.1",old.port(),view->property("certificate").toString(),{},"demo",password,false);
            QTRY_COMPARE(client.property("state").toString(),"offline");
            QVERIFY(!client.property("notice").toString().isEmpty());
            QVERIFY(client.property("notice").toString()!="connection_timeout");
            QCOMPARE(client.property("notice").toString(),QStringLiteral("certificate_rejected"));
            QVERIFY(client.problem().contains("证书验证失败"));
            shot(view,"certificate-error","V061_EVIDENCE");
            client.loginAccount("127.0.0.1",server.port(),view->property("certificate").toString(),{},"demo",password,false);
            QTRY_COMPARE(client.property("state").toString(),"online");
        }
        QVERIFY(QResource::unregisterResource(file));
    }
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
        alice.bind(engine);
        engine.load(QUrl("qrc:/Chat.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *view=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(view && view->isVisible());
        shot(view,"first-use","V061_EVIDENCE");
        emit alice.endpoint("localhost",server.port(),cert+"/ca.pem",{});
        shot(view,"login","V061_EVIDENCE");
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
        const auto invitation=QStringLiteral("你好！周末一起去看日落吗？我带相机。");
        QVERIFY(alice.send(invitation));
        const auto status=[&]{auto *rows=alice.messages(); return rows->data(rows->index(rows->rowCount()-1),Qt::UserRole).toMap().value("status").toString();};
        QTRY_COMPARE(status(),"服务器已保存 · 待送达");
        const auto mark=[&] {
            auto *rows=alice.messages();
            return rows->data(rows->index(rows->rowCount()-1),Qt::UserRole).toMap().value("mark").toString();
        };
        QCOMPARE(mark(),"saved");
        shot(view,"offline","V05_EVIDENCE");
        alice.configure("p/"+b,true,true);
        QTRY_VERIFY(alice.contact().value("pinned").toBool() && alice.contact().value("muted").toBool());
        alice.configure("p/"+b,false,false);
        QTRY_VERIFY(!alice.contact().value("pinned").toBool() && !alice.contact().value("muted").toBool());
        QVERIFY(QMetaObject::invokeMethod(view,"showInfo"));
        auto *details=view->findChild<QObject*>("contactDetails");
        QVERIFY(details);
        QTRY_VERIFY(details->property("visible").toBool());
        shot(view,"private-details","V05_EVIDENCE");
        QVERIFY(QMetaObject::invokeMethod(details,"close"));
        QVERIFY(router.sweep(QDateTime::currentSecsSinceEpoch()+Spool::lifetime+1));
        QTRY_COMPARE(status(),"服务器密文已过期");
        const auto expired=[&] {
            auto *rows=alice.messages();
            return rows->data(rows->index(rows->rowCount()-1),Qt::UserRole).toMap().value("id").toString();
        }();
        QCOMPARE(mark(),"expired");
        shot(view,"expired","V051_EVIDENCE");
        QVERIFY(alice.resend(expired));
        QTRY_COMPARE(status(),"服务器已保存 · 待送达");
        QVERIFY(alice.messages()->rowCount()>=2);
        const auto pending=alice.messages()->data(alice.messages()->index(1),Qt::UserRole).toMap().value("id").toString();
        QVERIFY(!pending.isEmpty() && pending!=expired);
        alice.quoteMessage(expired,"之前的消息");
        alice.logout();
        QTRY_COMPARE(alice.property("state").toString(),"offline");
        QCOMPARE(alice.messages()->rowCount(),0);
        QCOMPARE(alice.conversations()->rowCount(),0);
        QVERIFY(alice.property("peer").toString().isEmpty());
        QVERIFY(alice.property("number").toString().isEmpty());
        QVERIFY(alice.property("quote").toString().isEmpty());
        alice.loginAccount("localhost",server.port(),cert+"/ca.pem",{},"lin",password,false);
        QTRY_COMPARE(alice.property("state").toString(),"online");
        QTRY_COMPARE(alice.contacts()->rowCount(),1);
        QCOMPARE(alice.messages()->rowCount(),0);
        alice.select(b);
        QTRY_COMPARE(alice.messages()->rowCount(),2);
        const auto record=[&](int i) { return alice.messages()->data(alice.messages()->index(i),Qt::UserRole).toMap(); };
        QCOMPARE(record(0).value("body").toString(),invitation);
        QCOMPARE(record(1).value("body").toString(),invitation);
        QCOMPARE(record(0).value("id").toString(),expired);
        QCOMPARE(record(0).value("mark").toString(),"expired");
        QCOMPARE(record(1).value("id").toString(),pending);
        QCOMPARE(record(1).value("mark").toString(),"saved");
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
        alice.bind(engine);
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
        QSignalSpy banners(&bob,&Panel::banner);
        bob.setReading(false);
        bob.setProperty("notification",2);
        QVERIFY(alice.send("今晚七点讨论课程报告。"));
        QTRY_COMPARE(banners.size(),1);
        QCOMPARE(banners.first().first().toString(),QStringLiteral("收到新消息"));
        QTRY_COMPARE(bob.messages()->rowCount(),1);
        QTRY_VERIFY(alice.property("encrypted").toBool());
        auto dialog=view->findChild<QObject*>("safetyDialog");
        QVERIFY(dialog && QMetaObject::invokeMethod(dialog,"open"));
        QTRY_VERIFY(!dialog->property("picture").toString().isEmpty());
        QSignalSpy checks(&alice,&Panel::compared);
        QSignalSpy codes(&bob,&Panel::codeReady);
        bob.fingerprint(bob.property("peer").toString(),bob.property("number").toString());
        QTRY_COMPARE(codes.size(),1);
        QFile code(temp.filePath("scan.png"));
        QVERIFY(code.open(QIODevice::WriteOnly));
        QVERIFY(code.write(QByteArray::fromBase64(codes.first().last().toString().section(',',1).toLatin1()))>0);
        code.close();
        alice.compare(to,alice.property("number").toString(),QUrl::fromLocalFile(code.fileName()),false);
        QCOMPARE(checks.size(),1);
        QVERIFY(!checks.first().last().toBool());
        alice.compare(to,alice.property("number").toString(),QUrl::fromLocalFile(code.fileName()),true);
        QTRY_COMPARE(checks.size(),2);
        QVERIFY(checks.last().last().toBool());
        shot(view,"number");
        if (qEnvironmentVariableIsSet("E2EE_EVIDENCE")) {
            view->resize(800,600);
            view->setProperty("night",true);
            shot(view,"number-dark");
            view->setProperty("night",false);
        }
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
