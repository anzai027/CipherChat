#include "frames.h"
#include "accounts.h"
#include "blobstore.h"
#include "groupledger.h"
#include "guard.h"
#include "panel.h"
#include "secure.h"
#include "spool.h"
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

namespace {
struct Client {
    Guard gate;
    Panel panel;
    QQmlApplicationEngine engine;
    QQuickWindow *view=nullptr;
    explicit Client(const QString &root) : gate(root+".guard"),panel(root,true,QFileInfo(root).absoluteDir().filePath("received")) {
        panel.bind(engine);
        engine.rootContext()->setContextProperty("guard",&gate);
        engine.rootContext()->setContextProperty("reducedMotion",false);
        engine.load(QUrl("qrc:/Chat.qml"));
        if (!engine.rootObjects().isEmpty())
            view=qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    }
    QString state() const { return panel.property("state").toString(); }
    QString trust() const { return panel.property("trust").toString(); }
    QString id() const { return panel.property("profile").toMap().value("account").toString(); }
    QString number() const { return panel.property("number").toString(); }
    QVariantMap message(int index) {
        auto *rows=panel.messages();
        return rows->data(rows->index(index),Qt::UserRole).toMap();
    }
};

struct Step {
    QString name;
    QStringList clicks,keys,panels,menus,pages;
    int drags=0,inputs=0;
};
}

class Journey : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString folder;
    QString password=QUuid::createUuid().toString();
    Client *client=nullptr;
    QQuickWindow *view=nullptr;
    QJsonArray data;
    QString screen;
    Step step;
    quint16 port=0;

    QObject *find(const QString &name) const { return view->findChild<QObject *>(name); }
    QQuickItem *locate(const QString &name,QQuickItem *root=nullptr,const QString &id={}) const {
        if (!root) root=view->contentItem();
        for (auto *item:root->childItems()) {
            if (!item->isVisible()) continue;
            if (item->objectName()==name && (id.isEmpty() || item->property("note").toMap().value("id")==id)) return item;
            if (auto *found=locate(name,item,id)) return found;
        }
        return nullptr;
    }
    void stage() {
        if (!view || client->state()=="connecting") return;
        auto next=view->property("page").toString();
        if (client->state()!="online") {
            next=view->property("certificate").toString().isEmpty() ? "welcome" :
                 view->property("signup").toBool() ? "register" : "login";
        } else if (next=="settings") next=find("settings")->property("section").toString();
        if (screen!=next && !screen.isEmpty()) step.pages<<next;
        screen=next;
    }
    void begin(Client &user,const QString &name) {
        if (QTest::currentTestFailed()) return;
        client=&user;
        view=user.view;
        QVERIFY(view);
        step=Step{};
        step.name=name;
        qInfo().noquote()<<"step"<<name;
        if (!view->isActive()) view->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(view));
        screen.clear();
        stage();
    }
    void end() {
        if (QTest::currentTestFailed()) return;
        stage();
        data.append(QJsonObject{{"step",step.name},{"clicks",QJsonArray::fromStringList(step.clicks)},
                    {"text",step.inputs},{"keys",QJsonArray::fromStringList(step.keys)},{"drags",step.drags},
                    {"panels",QJsonArray::fromStringList(step.panels)},{"menus",QJsonArray::fromStringList(step.menus)},
                    {"pages",QJsonArray::fromStringList(step.pages)}});
        qInfo().noquote()<<"actions"<<step.clicks.size()<<"panels"<<step.panels.size()<<"pages"<<step.pages.size();
        if (!folder.isEmpty()) {
            QFile trace(folder+"/steps.json");
            QVERIFY(trace.open(QIODevice::WriteOnly));
            QVERIFY(trace.write(QJsonDocument(data).toJson())>0);
        }
    }
    void shot(const QString &key) {
        if (folder.isEmpty() || QTest::currentTestFailed()) return;
        QImage image;
        int stable=0;
        QVERIFY(view->isExposed());
        QVERIFY2(QTest::qWaitFor([&]{
            const auto frame=view->grabWindow();
            stable=!frame.isNull() && frame==image ? stable+1 : 0;
            image=frame;
            return stable>=3;
        },3000),qPrintable(key));
        QVERIFY(!image.isNull() && image.save(folder+"/"+key+".png"));
    }
    void open(const QString &key) {
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY2(find(key) && find(key)->property("opened").toBool(),qPrintable(key));
        step.panels<<key;
    }
    void closed(const QString &key) {
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY2(find(key) && !find(key)->property("visible").toBool(),qPrintable(key));
    }
    void click(const QString &name) {
        if (QTest::currentTestFailed()) return;
        stage();
        QTRY_VERIFY2(locate(name) && locate(name)->isEnabled(),qPrintable(name));
        auto *button=locate(name);
        const auto center=button->mapToScene(button->boundingRect().center()).toPoint();
        QVERIFY2(view->contentItem()->contains(center),qPrintable(name));
        QTest::mouseClick(view,Qt::LeftButton,{},center);
        step.clicks<<name;
    }
    void type(const QString &name,const QString &value) {
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY2(locate(name),qPrintable(name));
        if (!locate(name)->hasActiveFocus()) click(name);
        QTRY_VERIFY2(locate(name)->hasActiveFocus(),qPrintable(name));
        auto *field=locate(name);
        if (!field->property("text").toString().isEmpty()) QTest::keyClick(view,Qt::Key_A,Qt::ControlModifier);
        QInputMethodEvent input;
        input.setCommitString(value);
        QCoreApplication::sendEvent(field,&input);
        QVERIFY2(field->property("text").toString()==value,qPrintable(name));
        ++step.inputs;
    }
    void shortcut(Qt::Key key) {
        QTest::keyClick(view,key,Qt::ControlModifier);
        step.keys<<(key==Qt::Key_K ? "Ctrl+K" : "Ctrl+F");
    }
    void enter(bool shift=false) {
        QTest::keyClick(view,Qt::Key_Return,shift ? Qt::ShiftModifier : Qt::NoModifier);
        step.keys<<(shift ? "Shift+Enter" : "Enter");
    }
    void escape(const QString &key) {
        QTest::keyClick(view,Qt::Key_Escape);
        step.keys<<"Esc";
        closed(key);
    }
    void account(Client &user,const QString &nickname,const QString &username) {
        begin(user,"connect-"+username);
        QVERIFY(view->property("certificate").toString().isEmpty());
        click("join");
        open("connection");
        if (username=="lin") {
            type("address","localhost:"+QString::number(port));
            QCOMPARE(find("port")->property("text").toInt(),int(port));
            enter();
            QTRY_COMPARE(find("address")->property("text").toString(),QStringLiteral("localhost"));
            QCOMPARE(find("port")->property("text").toInt(),int(port));
            QTRY_VERIFY(locate("path")->hasActiveFocus());
        } else {
            type("address","localhost");
            type("port",QString::number(port));
        }
        type("path",dir.filePath("cert/ca.pem"));
        click("apply");
        closed("connection");
        QTRY_VERIFY(locate("username"));
        end();

        begin(user,"register-"+username);
        click("toggleAccount");
        type("nickname",nickname);
        type("username",username);
        type("password",password);
        click("join");
        QTRY_COMPARE(user.state(),"online");
        QTRY_COMPARE(user.panel.property("profile").toMap().value("name").toString(),nickname);
        QVERIFY(find("password")->property("text").toString().isEmpty());
        end();
    }
    void verify(Client &user,const QString &name) {
        begin(user,name);
        if (name=="verify") {
            click("openDetails");
            open("contactDetails");
            shot("verify-contact");
            click("viewNumber");
        } else click("attachmentPicker");
        open("safetyDialog");
        QTRY_VERIFY(!find("safetyDialog")->property("picture").toString().isEmpty());
        shot(name=="verify" ? "verify-number" : "verify-file");
        click("verifyNumber");
        closed("safetyDialog");
        QTRY_COMPARE(user.trust(),"verified");
        end();
    }
    void drag(const QList<QUrl> &urls) {
        QMimeData payload;
        payload.setUrls(urls);
        const auto pos=view->contentItem()->boundingRect().center().toPoint();
        QDragEnterEvent event(pos,Qt::CopyAction,&payload,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(view,&event);
        QVERIFY(event.isAccepted());
        QTRY_VERIFY(locate("dropShade"));
        if (urls.size()>1) shot("drag");
        QDropEvent drop(pos,Qt::CopyAction,&payload,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(view,&drop);
        QVERIFY(drop.isAccepted());
        ++step.drags;
    }
    void save(const QVariantMap &message,const QString &file,bool direct=false) {
        const auto id=message.value("id").toString();
        QTRY_VERIFY(locate("messageBubble",nullptr,id));
        auto *bubble=locate("messageBubble",nullptr,id);
        if (direct) {
            QPointer<QQuickItem> button=locate("saveFileIcon",bubble);
            QPointer<QQuickItem> row=bubble->parentItem();
            QVERIFY(button && button->isEnabled());
            QCOMPARE(button->property("symbol").toString(),QStringLiteral("download"));
            const auto first=button->mapToScene(button->boundingRect().center());
            const auto point=first.toPoint();
            QVERIFY(view->contentItem()->contains(point));
            // 切回窗口时先让系统投递光标进入事件，再在原坐标测试悬停。
            QTRY_VERIFY(row && row->opacity()==1);
            QVERIFY(button && button->isVisible() && button->isEnabled());
            const auto center=button->mapToScene(button->boundingRect().center());
            QCOMPARE(center.x(),first.x());
            QVERIFY(qAbs(first.y()-center.y())<=9.01);
            QVERIFY(button->contains(button->mapFromScene(point)));
            QPointer<QQuickItem> list=locate("conversationMessages");
            const auto height=list ? list->height() : -1;
            QTest::mouseMove(view,point);
            if (button && !button->contains(button->mapFromScene(point)))
                qInfo()<<"save moved"<<first<<center<<button->mapToScene(button->boundingRect().center())
                       <<"list heights"<<height<<(list ? list->height() : -1);
            QTRY_VERIFY(button && button->property("hovered").toBool());
            shot(message.value("media").toString().startsWith("image/") ? "hover-save" : "hover-file");
            QVERIFY(button && button->contains(button->mapFromScene(point)));
            QTest::mouseClick(view,Qt::LeftButton,{},point);
            step.clicks<<"saveFileIcon";
            QVERIFY(!locate("saveAttachment"));
        } else {
            const auto point=bubble->mapToScene(bubble->boundingRect().center()).toPoint();
            QContextMenuEvent menu(QContextMenuEvent::Mouse,point,view->mapToGlobal(point));
            QCoreApplication::sendEvent(view,&menu);
            auto *actions=bubble->findChild<QObject *>("messageMenu");
            QVERIFY(actions);
            QTRY_VERIFY(actions->property("opened").toBool());
            QTRY_VERIFY(locate("saveAttachment"));
            step.clicks<<"right-click";
            step.menus<<"messageMenu";
            shot("save-as");
            click("saveAttachment");
        }
        auto *dialog=find("exportDialog");
        QVERIFY(dialog);
        QTRY_COMPARE(dialog->property("message").toString(),id);
        QTRY_VERIFY(dialog->property("visible").toBool());
        step.panels<<"exportDialog";
        const auto suggested=dialog->property("selectedFile").toUrl().fileName();
        QCOMPARE(suggested,QFileInfo(file).fileName());
        const auto copy=dir.filePath("received/"+suggested);
        QVERIFY(!QFileInfo::exists(copy));
        const auto dest=QUrl::fromLocalFile(copy);
        QCOMPARE(client->panel.suggestion(suggested).value("url").toUrl(),dest);
        QTRY_COMPARE(dialog->property("selectedFile").toUrl(),dest);
        QVERIFY(QMetaObject::invokeMethod(dialog,"accept"));
        closed("exportDialog");
        QCOMPARE(dialog->property("selectedFile").toUrl(),dest);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(copy) && !client->panel.property("fileBusy").toBool(),15000);
        QFile original(file),saved(copy);
        QVERIFY(original.open(QIODevice::ReadOnly) && saved.open(QIODevice::ReadOnly));
        QVERIFY(original.readAll()==saved.readAll());
    }

private slots:
    void walk() {
        QTest::failOnWarning(QRegularExpression(R"(^qrc:/.*\.qml:)"));
        QVERIFY(dir.isValid());
        QCoreApplication::setOrganizationName("CipherChatJourney");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
        folder=qEnvironmentVariable("CIPHERCHAT_WALK");
        if (!folder.isEmpty()) QVERIFY(QDir().mkpath(folder));
        const auto cert=dir.filePath("cert"),db=dir.filePath("accounts");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        Accounts records(db);
        Spool spool(db);
        GroupLedger groups(db);
        BlobStore blobs(dir.path());
        SecureRouter router(db,&records,&spool,&groups,&blobs);
        ChatServer server(&router);
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        port=server.port();
        Client a(dir.filePath("a")),b(dir.filePath("b"));
        for (auto *user:{&a,&b}) {
            QVERIFY(user->view);
            user->view->resize(1024,680);
            QVERIFY(QTest::qWaitForWindowExposed(user->view));
        }
        account(a,"许知夏","summer");
        if (QTest::currentTestFailed()) return;
        shot("new-account");
        begin(a,"logout");
        click("nav-settings");
        click("devicesLink");
        click("signOut");
        QTRY_COMPARE(a.state(),"offline");
        end();
        begin(a,"login");
        QTRY_COMPARE(find("username")->property("text").toString(),"summer");
        shot("again-login");
        QTRY_VERIFY(locate("password") && locate("password")->hasActiveFocus());
        type("password",password);
        enter();
        QTRY_COMPARE(a.state(),"online");
        end();
        account(b,"林小满","lin");
        if (QTest::currentTestFailed()) return;
        begin(a,"add");
        click("nav-contacts");
        type("findFriend","lin");
        enter();
        QTRY_COMPARE(a.panel.property("match").toMap().value("account").toString(),b.id());
        shot("found");
        click("sendContact");
        QTRY_COMPARE(a.panel.property("requests").toList().size(),1);
        QTRY_VERIFY(!locate("sendContact"));
        shot("sent");
        end();

        begin(b,"accept");
        QTRY_VERIFY(locate("requestBadge"));
        click("nav-contacts");
        QTRY_VERIFY(locate("acceptFriend"));
        shot("request");
        click("acceptFriend");
        QTRY_VERIFY(records.friends(QUuid(a.id()),QUuid(b.id())));
        QTRY_VERIFY(a.panel.contacts()->rowCount()==1 && b.panel.contacts()->rowCount()==1);
        end();
        for (auto *user:{&a,&b}) {
            begin(*user,user==&a ? "chat" : "accept-device");
            if (user==&a) {
                QTRY_VERIFY(locate("chatContact"));
                QVERIFY(!locate("sendContact"));
                shot("friends");
                click("chatContact");
            } else click("friendRow");
            QTRY_COMPARE(user->trust(),"new");
            if (user==&a) shot("trust");
            click("acceptContact");
            QTRY_COMPARE(user->number().size(),60);
            end();
        }
        QVERIFY(a.number()==b.number());
        verify(a,"verify");
        if (QTest::currentTestFailed()) return;
        verify(b,"verify-other");
        if (QTest::currentTestFailed()) return;
        begin(a,"text");
        type("composer","明天见！");
        enter();
        QTRY_COMPARE(b.panel.messages()->rowCount(),1);
        QCOMPARE(b.message(0).value("body").toString(),"明天见！");
        end();

        begin(b,"multiline");
        type("composer","好");
        enter(true);
        auto *edit=locate("composer");
        QVERIFY(edit);
        QVERIFY(edit->property("text").toString().contains('\n'));
        QInputMethodEvent preedit("zhao",{});
        QCoreApplication::sendEvent(edit,&preedit);
        QVERIFY(edit->property("inputMethodComposing").toBool());
        enter();
        QCOMPARE(a.panel.messages()->rowCount(),1);
        QInputMethodEvent commit;
        commit.setCommitString("早上六点集合。");
        QCoreApplication::sendEvent(edit,&commit);
        QVERIFY(!edit->property("inputMethodComposing").toBool());
        click("sendMessage");
        QTRY_COMPARE(a.panel.messages()->rowCount(),2);
        QCOMPARE(a.message(1).value("body").toString(),"好\n早上六点集合。");
        shot("reply");
        end();
        begin(b,"photo");
        const auto picture=dir.filePath("湖畔.png");
        QImage art(640,360,QImage::Format_RGB32);
        art.fill(QColor("#e2f6e1"));
        {
            QPainter p(&art);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#f7bd71"));
            p.drawEllipse(QPoint(423,126),70,70);
            p.setBrush(QColor("#74b19a"));
            p.drawPolygon(QPolygon{{0,160},{310,111},{640,178},{640,360},{0,360}});
            p.setBrush(QColor("#248175"));
            p.drawPolygon(QPolygon{{0,198},{236,237},{580,126},{640,143},{640,360},{0,360}});
            p.fillRect(0,224,640,136,QColor("#84c9c6"));
        }
        QVERIFY(art.save(picture));
        QFile source(picture);
        QVERIFY(source.open(QIODevice::ReadOnly));
        QVERIFY(source.size()>0);
        source.close();
        QTRY_VERIFY(view->property("canAttach").toBool());
        drag({QUrl::fromLocalFile(picture)});
        QTRY_VERIFY_WITH_TIMEOUT(a.message(2).value("file").toBool(),15000);
        QCOMPARE(a.message(2).value("body").toString(),"湖畔.png");
        QVERIFY(!a.message(2).value("fileVerified").toBool());
        QVERIFY(a.message(2).value("fileSource").toString().isEmpty());
        QTRY_COMPARE(b.message(2).value("body").toString(),"湖畔.png");
        shot("photo-sent");
        QVERIFY(!b.message(2).value("fileVerified").toBool());
        QVERIFY(b.message(2).value("fileLocal").toBool());
        QVERIFY(b.message(2).value("fileSource").toString().startsWith("image://saved/"));
        QVERIFY(locate("openImage"));
        end();
        begin(a,"receive");
        QVERIFY(QDir().mkpath(dir.filePath("received")));
        shot("receive-ready");
        save(a.message(2),picture,true);
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(a.message(2).value("fileVerified").toBool());
        QTRY_VERIFY(locate("openImage"));
        shot("received");
        auto local=[this](const QVariantMap &row) {
            auto *file=locate("messageBubble",nullptr,row.value("id").toString());
            auto *meta=file ? locate("fileMeta",file) : nullptr;
            return meta && meta->property("text").toString().contains("已保存到本机");
        };
        QVERIFY(local(a.message(2)));
        QVERIFY2(!locate("feedback"),"Saved image should only show a local status in the visible bubble");
        end();
        begin(a,"preview");
        click("openImage");
        open("imageViewer");
        shot("preview");
        QVERIFY(!locate("feedback"));
        click("zoomIn");
        QTRY_COMPARE(find("imageViewer")->property("zoom").toInt(),2);
        shot("zoom");
        escape("imageViewer");
        end();
        begin(a,"batch");
        QList<QUrl> urls;
        for (const auto &name:{"集合地点.txt","沿途补给.txt"}) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            QVERIFY(f.write(QUuid::createUuid().toRfc4122())>0);
            urls<<QUrl::fromLocalFile(f.fileName());
        }
        drag(urls);
        open("confirmFiles");
        QCOMPARE(b.panel.messages()->rowCount(),3);
        shot("batch");
        click("confirmSheet");
        closed("confirmFiles");
        QTRY_VERIFY_WITH_TIMEOUT(b.message(4).value("file").toBool(),15000);
        end();
        begin(b,"file");
        shot("files-ready");
        save(b.message(4),urls.last().toLocalFile());
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(b.message(4).value("fileVerified").toBool());
        shot("files");
        QVERIFY(local(b.message(4)));
        QVERIFY(!local(b.message(3)));
        QVERIFY2(!locate("feedback"),"A file confirmation must not cover the text or the time");
        end();
        begin(b,"save-icon");
        save(b.message(3),urls.first().toLocalFile(),true);
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(local(b.message(3)));
        QVERIFY(local(b.message(4)));
        QVERIFY(!locate("feedback"));
        shot("saved-both");
        end();
        begin(a,"group");
        click("newGroup");
        open("groupForm");
        type("groupName","周末山行计划");
        click("invitePerson");
        shot("create");
        QSignalSpy created(&a.panel,&Panel::roomCreated);
        connect(&a.panel,&Panel::roomCreated,this,[this]{
            qInfo()<<"created during closing"<<find("groupForm")->property("visible").toBool();
        });
        click("confirmSheet");
        closed("groupForm");
        QTRY_VERIFY(b.panel.groups().value(0).toMap().value("invited").toBool());
        QTRY_COMPARE(created.size(),1);
        QTRY_VERIFY(view->property("inGroup").toBool());
        QTRY_COMPARE(a.panel.group().value("room"),b.panel.groups().value(0).toMap().value("room"));
        QTRY_COMPARE(a.panel.group().value("pending").toList().size(),1);
        QCOMPARE(a.panel.group().value("role").toString(),"owner");
        QVERIFY(locate("emptyGroupAction") && !locate("composer"));
        shot("created");
        end();
        begin(a,"pending");
        click("emptyGroupAction");
        open("members");
        shot("pending");
        click("pendingMember");
        open("groupConfirm");
        shot("cancel-invite");
        escape("groupConfirm");
        QCOMPARE(a.panel.group().value("pending").toList().size(),1);
        escape("members");
        end();
        begin(b,"invite");
        QTRY_VERIFY(locate("conversationRow"));
        if (!view->property("inGroup").toBool()) {
            QQuickItem *row=nullptr;
            QTRY_VERIFY((row=groupRow(view->contentItem())));
            QTest::mouseClick(view,Qt::LeftButton,{},row->mapToScene(row->boundingRect().center()).toPoint());
            step.clicks<<"groupRow";
        }
        QTRY_VERIFY(locate("acceptGroup"));
        shot("invitation");
        click("acceptGroup");
        QTRY_VERIFY(b.panel.group().value("canSend").toBool());
        end();
        begin(b,"group-message");
        type("composer","明早六点在北门碰面。");
        enter();
        QTRY_COMPARE(b.panel.messages()->rowCount(),1);
        QTRY_VERIFY(b.message(0).value("mark").toString()=="double" || b.message(0).value("mark").toString()=="read");
        shot("group");
        end();
        begin(b,"members");
        click("openDetails");
        open("members");
        bool self=false;
        for (const auto &value:b.panel.group().value("members").toList()) {
            const auto person=value.toMap();
            if (person.value("account")==b.panel.property("profile").toMap().value("account")) {
                QCOMPARE(person.value("name"),b.panel.property("profile").toMap().value("name"));
                self=true;
            }
        }
        QVERIFY(self);
        QVERIFY(!locate("inviteFriend"));
        shot("members");
        escape("members");
        end();
        begin(b,"draft");
        type("composer","留在群聊的草稿");
        click("nav-contacts");
        click("friendRow");
        QTRY_VERIFY(!b.view->property("inGroup").toBool() && locate("composer"));
        QVERIFY(locate("composer")->property("text").toString().isEmpty());
        shot("draft");
        auto *room=groupRow(view->contentItem());
        QVERIFY(room);
        QVERIFY(!locate("previewName",room) && !locate("receipt",room));
        QVERIFY(locate("previewText",room));
        QCOMPARE(locate("previewText",room)->property("text").toString(),"草稿");
        QTest::mouseClick(view,Qt::LeftButton,{},room->mapToScene(room->boundingRect().center()).toPoint());
        step.clicks<<"groupRow";
        QTRY_COMPARE(locate("composer")->property("text").toString(),"留在群聊的草稿");
        QTRY_COMPARE(b.panel.messages()->rowCount(),1);
        QCOMPARE(b.message(0).value("body").toString(),"明早六点在北门碰面。");
        QTRY_VERIFY(locate("previewName",room) && locate("receipt",room));
        QCOMPARE(locate("previewName",room)->property("text").toString(),"我");
        QVERIFY(locate("previewText",room)->property("text").toString().contains("明早六点"));
        shot("returned");
        end();
        begin(b,"profile");
        click("nav-contacts");
        QTRY_VERIFY(locate("friendRow"));
        QVERIFY(!view->grabWindow().isNull());
        auto *contact=locate("friendRow");
        QVERIFY(contact);
        auto place=contact->mapToScene(contact->boundingRect().center()).toPoint();
        QTest::mouseMove(view,place);
        QTRY_VERIFY(locate("friendDetails"));
        shot("contact-hover");
        QTest::mouseMove(view,place+QPoint(1,0));
        QTRY_VERIFY(locate("friendDetails"));
        auto *action=locate("friendDetails");
        QTest::mouseMove(view,action->mapToScene(action->boundingRect().center()).toPoint());
        QTRY_VERIFY(locate("friendDetails") && locate("friendDetails")->property("hovered").toBool());
        click("friendDetails");
        open("contactDetails");
        QCOMPARE(view->property("page").toString(),"contacts");
        QVERIFY(find("composer")->property("text").toString().isEmpty());
        shot("details");
        escape("contactDetails");
        end();
        begin(b,"settings");
        click("nav-settings");
        click("nightSwitch");
        QTRY_VERIFY(view->property("night").toBool());
        shot("night");
        end();
        begin(b,"security");
        click("securityLink");
        QTRY_VERIFY(b.panel.property("security").toMap().value("certificate").toBool());
        shot("security");
        end();
        begin(b,"switch");
        click("nav-chat");
        QTRY_VERIFY(locate("composer") && !view->property("inGroup").toBool());
        const auto key=a.panel.group().value("room").toString();
        auto bounds=[&](QQuickItem *item) {
            return item ? item->mapRectToScene(QRectF(QPointF(),item->size())) : QRectF{};
        };
        qInfo()<<"before layout"<<bounds(groupRow(view->contentItem()))<<bounds(locate("filter"));
        const auto frame=view->grabWindow();
        QVERIFY(!frame.isNull());
        if (!folder.isEmpty()) QVERIFY(frame.save(folder+"/switch-ready.png"));
        const auto initial=bounds(groupRow(view->contentItem()));
        const auto headerbox=bounds(locate("filter"));
        qInfo()<<"after layout"<<initial<<headerbox;
        QVERIFY(!initial.isEmpty() && !headerbox.isEmpty() && initial.top()>=headerbox.bottom());
        int blank=0;
        QElapsedTimer clock;
        clock.start();
        for (int i=0;i<24;++i) {
            const bool group=i%2==0;
            auto *tile=groupRow(view->contentItem(),group);
            QVERIFY(tile);
            const auto center=tile->mapToScene(tile->boundingRect().center()).toPoint();
            QVERIFY(view->contentItem()->contains(center));
            QTest::mouseClick(view,Qt::LeftButton,{},center);
            if (view->property("inGroup").toBool()!=group) {
                qInfo()<<"miss"<<i<<center<<bounds(tile)<<view->isActive();
                if (!folder.isEmpty()) view->grabWindow().save(folder+"/miss.png");
            }
            step.clicks<<(group ? "groupRow" : "privateRow");
            QCOMPARE(view->property("inGroup").toBool(),group);
            QCOMPARE(b.panel.property("peer").toString(),group ? key : a.id());
            const auto count=b.panel.messages()->rowCount();
            if (!count) ++blank;
            for (int j=0;j<count;++j) QCOMPARE(b.message(j).value("account").toString(),group ? key : a.id());
            QCOMPARE(locate("composer")->property("text").toString(),group ? "留在群聊的草稿" : "");
            if (!folder.isEmpty() && i<4) {
                const auto image=view->grabWindow();
                QVERIFY(!image.isNull() && image.save(folder+"/switch"+QString::number(i)+".png"));
            }
        }
        qInfo()<<"switches"<<24<<"empty"<<blank<<"elapsed-ms"<<clock.elapsed();
        QCOMPARE(blank,0);
        QTRY_COMPARE(b.panel.messages()->rowCount(),5);
        QTRY_COMPARE(b.trust(),QString("verified"));
        shot("switched");
        end();
        begin(a,"burst");
        auto *peer=groupRow(view->contentItem(),false);
        QVERIFY(peer);
        QTest::mouseClick(view,Qt::LeftButton,{},peer->mapToScene(peer->boundingRect().center()).toPoint());
        step.clicks<<"privateRow";
        QTRY_COMPARE(a.trust(),QString("verified"));
        QTRY_COMPARE(a.panel.messages()->rowCount(),5);
        QTest::mouseMove(view,QPoint(1,1));
        shot("before-burst");
        const auto crop=[&](const QString &key) {
            auto *item=locate(key);
            if (!item) return QImage{};
            auto area=item->mapRectToScene(item->boundingRect());
            if (key=="openDetails") area.setLeft(area.center().x());
            const auto image=view->grabWindow();
            const auto scale=double(image.width())/view->width();
            return image.copy(QTransform::fromScale(scale,scale).mapRect(area).toAlignedRect());
        };
        const auto header=crop("openDetails");
        const auto button=crop("sendMessage");
        QVERIFY(!header.isNull() && !button.isNull());
        QSignalSpy additions(b.panel.messages(),&QAbstractItemModel::rowsInserted);
        const QStringList lines{"到车站啦","A 口见","这边有便利店","你想喝什么？","热茶可以吗","对了","我带了两件雨衣",
                                "还有相机和三脚架","人有点多","我在路牌旁边","浅蓝色外套","看到你啦！"};
        clock.restart();
        for (const auto &line:lines) {
            type("composer",line);
            enter();
            QVERIFY(locate("composer")->property("text").toString().isEmpty());
        }
        const auto sent=clock.elapsed();
        QTRY_COMPARE(b.panel.messages()->rowCount(),5+lines.size());
        QTRY_COMPARE(a.panel.messages()->rowCount(),5+lines.size());
        QSet<QString> ids;
        for (int i=0;i<lines.size();++i) {
            const auto incoming=b.message(i+5);
            const auto outgoing=a.message(i+5);
            QCOMPARE(incoming.value("body").toString(),lines[i]);
            QCOMPARE(outgoing.value("body").toString(),lines[i]);
            QVERIFY(!incoming.value("mine").toBool() && outgoing.value("mine").toBool());
            const auto id=incoming.value("id").toString();
            QVERIFY(!id.isEmpty() && !ids.contains(id));
            ids.insert(id);
            QTRY_VERIFY(a.message(i+5).value("mark")=="double" || a.message(i+5).value("mark")=="read");
        }
        qInfo()<<"burst messages"<<lines.size()<<"entry-ms"<<sent<<"delivered-ms"<<clock.elapsed()<<"updates"<<additions.size();
        shot("burst");
        QTRY_VERIFY(header==crop("openDetails"));
        QTRY_VERIFY(button==crop("sendMessage"));
        end();
        begin(b,"arrival");
        QTRY_VERIFY(find("conversationMessages")->property("atYEnd").toBool());
        shot("arrival");
        end();
        begin(b,"find-file");
        shortcut(Qt::Key_F);
        open("historyDialog");
        QTRY_VERIFY(locate("historyQuery") && locate("historyQuery")->hasActiveFocus());
        type("historyQuery","湖畔");
        enter();
        auto found=[&](const QString &term){
            return b.panel.keyword()==term && !b.panel.property("looking").toBool() &&
                   !b.panel.property("searchFailed").toBool();
        };
        auto hits=[&]{ return b.panel.property("matches").toList(); };
        QTRY_VERIFY(found("湖畔"));
        QCOMPARE(hits().size(),1);
        const auto file=hits().first().toMap();
        QVERIFY(file.value("file").toBool());
        QCOMPARE(file.value("body").toString(),"湖畔.png");
        QCOMPARE(file.value("sender").toString(),"林小满");
        QCOMPARE(file.value("author").toString(),b.id());
        QTRY_VERIFY(locate("resultSender"));
        QCOMPARE(locate("resultSender")->property("text").toString(),"我");
        shot("file-search");
        type("historyQuery","三脚架");
        QTRY_COMPARE(find("searchResults")->property("count").toInt(),0);
        enter();
        QTRY_VERIFY(found("三脚架"));
        QCOMPARE(hits().size(),1);
        QCOMPARE(hits().first().toMap().value("sender").toString(),"许知夏");
        QCOMPARE(hits().first().toMap().value("body").toString(),"还有相机和三脚架");
        shot("text-search");
        escape("historyDialog");
        end();
        begin(b,"find-room");
        shortcut(Qt::Key_K);
        QTRY_VERIFY(locate("filter") && locate("filter")->hasActiveFocus());
        type("filter","周末");
        QTRY_COMPARE(b.panel.conversations()->rowCount(),1);
        QTRY_VERIFY(groupRow(view->contentItem()));
        shot("filter-room");
        enter();
        QTRY_COMPARE(b.panel.property("peer").toString(),key);
        QTRY_VERIFY(view->property("inGroup").toBool());
        QTRY_COMPARE(b.panel.conversations()->rowCount(),2);
        QCOMPARE(locate("filter")->property("text").toString(),QString());
        QCOMPARE(locate("composer")->property("text").toString(),"留在群聊的草稿");
        QVERIFY(b.panel.keyword().isEmpty() && hits().isEmpty());
        end();
        begin(b,"find-message");
        shortcut(Qt::Key_F);
        open("historyDialog");
        QTRY_VERIFY(locate("historyQuery") && locate("historyQuery")->hasActiveFocus());
        shortcut(Qt::Key_K);
        QVERIFY(locate("historyQuery")->hasActiveFocus());
        type("historyQuery","北门");
        enter();
        QTRY_VERIFY(found("北门"));
        QCOMPARE(hits().size(),1);
        const auto match=hits().first().toMap();
        QCOMPARE(match.value("body").toString(),"明早六点在北门碰面。");
        QCOMPARE(match.value("author").toString(),b.id());
        QVERIFY(match.value("mine").toBool());
        QVERIFY(match.value("stamp").toLongLong()>0);
        shot("my-search");
        escape("historyDialog");
        QCOMPARE(locate("composer")->property("text").toString(),"留在群聊的草稿");
        QCOMPARE(b.panel.messages()->rowCount(),1);
        end();
        begin(a,"find-author");
        shortcut(Qt::Key_K);
        QTRY_VERIFY(locate("filter") && locate("filter")->hasActiveFocus());
        type("filter","周末山行");
        QTRY_COMPARE(a.panel.conversations()->rowCount(),1);
        enter();
        QTRY_COMPARE(a.panel.property("peer").toString(),key);
        QTRY_VERIFY(view->property("inGroup").toBool());
        shortcut(Qt::Key_F);
        open("historyDialog");
        type("historyQuery","北门");
        enter();
        QTRY_VERIFY(a.panel.keyword()=="北门" && !a.panel.property("looking").toBool());
        const auto list=a.panel.property("matches").toList();
        QCOMPARE(list.size(),1);
        QCOMPARE(list.first().toMap().value("author").toString(),b.id());
        QCOMPARE(list.first().toMap().value("sender").toString(),"林小满");
        QTRY_VERIFY(locate("resultSender"));
        QCOMPARE(locate("resultSender")->property("text").toString(),"林小满");
        shot("group-search");
        escape("historyDialog");
        QCOMPARE(a.panel.messages()->rowCount(),1);
        end();
        begin(a,"group-reply");
        QTRY_VERIFY(locate("composer")->hasActiveFocus());
        const auto original=a.message(0).value("id").toString();
        QTRY_VERIFY(locate("messageBubble",nullptr,original));
        auto *received=locate("messageBubble",nullptr,original);
        const auto location=received->mapToScene(received->boundingRect().center()).toPoint();
        QContextMenuEvent options(QContextMenuEvent::Mouse,location,view->mapToGlobal(location));
        QCoreApplication::sendEvent(view,&options);
        auto *actions=received->findChild<QObject *>("messageMenu");
        QVERIFY(actions);
        QTRY_VERIFY(actions->property("opened").toBool());
        step.clicks<<"right-click";
        step.menus<<"messageMenu";
        click("chooseReply");
        QTRY_VERIFY(locate("replyLabel") && locate("composer")->hasActiveFocus());
        QCOMPARE(locate("replyLabel")->property("text").toString(),"回复 林小满");
        type("composer","好，我在出口等你。");
        QTRY_VERIFY(!actions->property("visible").toBool());
        shot("reply-entry");
        auto focus=[&] {
            auto *current=view->activeFocusItem();
            qInfo()<<"reply focus"<<(current ? current->objectName() : QString{})
                    <<(current ? current->metaObject()->className() : "none")
                    <<"menu"<<actions->property("visible").toBool()<<"canSend"<<locate("sendMessage")->isEnabled();
        };
        focus();
        QVERIFY(view->isActive());
        QVERIFY(locate("composer")->hasActiveFocus());
        QSignalSpy sentReply(&a.panel,&Panel::groupSent);
        enter();
        if (!folder.isEmpty()) QVERIFY(view->grabWindow().save(folder+"/after-key.png"));
        QTRY_COMPARE(sentReply.size(),1);
        QVERIFY(sentReply.first().at(2).toBool());
        QTRY_COMPARE(a.panel.messages()->rowCount(),2);
        QTRY_COMPARE(b.panel.messages()->rowCount(),2);
        QCOMPARE(b.message(1).value("reply").toString(),original);
        QCOMPARE(b.message(1).value("body").toString(),"好，我在出口等你。");
        QCOMPARE(a.panel.reference(original,true),QStringLiteral("林小满：明早六点在北门碰面。"));
        QCOMPARE(b.panel.reference(original,true),QStringLiteral("我：明早六点在北门碰面。"));
        QTRY_VERIFY(a.message(1).value("mark")=="double" || a.message(1).value("mark")=="read");
        QTRY_VERIFY(!locate("replyLabel") && locate("composer")->property("text").toString().isEmpty());
        shot("reply-sent");
        end();
        begin(b,"keyboard");
        QCOMPARE(locate("composer")->property("text").toString(),"留在群聊的草稿");
        shot("reply-received");
        shortcut(Qt::Key_K);
        QTRY_VERIFY(locate("filter")->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Escape);
        step.keys<<"Esc";
        QTRY_VERIFY(locate("composer")->hasActiveFocus());
        QCOMPARE(locate("composer")->property("text").toString(),"留在群聊的草稿");
        end();

        begin(a,"away");
        shot("before-away");
        click("nav-settings");
        click("devicesLink");
        click("signOut");
        QTRY_COMPARE(a.state(),"offline");
        shot("signed-out");
        const auto rows=a.panel.messages()->rowCount();
        const auto peers=a.panel.contacts()->rowCount();
        const auto chats=a.panel.conversations()->rowCount();
        const bool selected=!a.panel.property("peer").toString().isEmpty();
        qInfo()<<"signed out"<<rows<<peers<<chats<<selected;
        end();
        begin(b,"expiry");
        type("composer","返回时从南门走。");
        enter();
        QTRY_COMPARE(b.panel.messages()->rowCount(),3);
        QTRY_COMPARE(b.message(2).value("mark").toString(),"saved");
        const auto previous=b.message(2).value("id").toString();
        QVERIFY(!previous.isEmpty());
        shot("queued");
        // 仅推进隔离服务器的过期检查。
        QVERIFY(router.sweep(QDateTime::currentSecsSinceEpoch()+Spool::lifetime+1));
        QTRY_COMPARE(b.message(2).value("mark").toString(),"expired");
        QTRY_VERIFY(b.message(2).value("resend").toBool());
        shot("expired");
        end();
        begin(b,"resend");
        auto *prefs=find("localPreferences");
        QVERIFY(prefs);
        prefs->setProperty("reduced",true);
        QTRY_VERIFY(view->property("simplified").toBool());
        QTRY_VERIFY(locate("messageBubble",nullptr,previous));
        auto *old=locate("messageBubble",nullptr,previous);
        auto *retry=old->findChild<QObject *>("messageMenu");
        QVERIFY(retry);
        const auto point=old->mapToScene(old->boundingRect().center()).toPoint();
        QContextMenuEvent more(QContextMenuEvent::Mouse,point,view->mapToGlobal(point));
        QCoreApplication::sendEvent(view,&more);
        QTRY_VERIFY(retry->property("opened").toBool());
        step.clicks<<"right-click";
        step.menus<<"messageMenu";
        const auto area=[&](const QString &name) {
            auto *entry=locate(name);
            return entry ? entry->mapRectToScene(entry->boundingRect()) : QRectF{};
        };
        // 减少动画时菜单可先打开，实际行位置由布局决定。
        auto ready=[&] {
            const auto copy=area("copyMessage");
            const auto send=area("resendMessage");
            const auto info=area("openMessageInfo");
            return !copy.isEmpty() && !send.isEmpty() && !info.isEmpty() &&
                   copy.bottom()<=send.top() && send.bottom()<=info.top() &&
                   view->contentItem()->boundingRect().contains(send);
        };
        const auto firstMenu=view->grabWindow();
        QVERIFY(!firstMenu.isNull());
        QVERIFY(ready());
        if (!folder.isEmpty()) QVERIFY(firstMenu.save(folder+"/resend-first.png"));
        QSignalSpy fired(locate("resendMessage"),SIGNAL(triggered()));
        QVERIFY(fired.isValid());
        shot("resend-menu");
        click("resendMessage");
        QTRY_COMPARE(fired.size(),1);
        open("resendGroup");
        QVERIFY(find("resendGroup")->property("ready").toBool());
        QCOMPARE(b.panel.messages()->rowCount(),3);
        QCOMPARE(b.message(2).value("mark").toString(),"expired");
        shot("resend");
        click("confirmSheet");
        closed("resendGroup");
        QTRY_COMPARE(b.panel.messages()->rowCount(),4);
        QCOMPARE(b.message(2).value("mark").toString(),"expired");
        QTRY_COMPARE(b.message(3).value("mark").toString(),"saved");
        const auto current=b.message(3).value("id").toString();
        QVERIFY(!current.isEmpty() && current!=previous);
        QCOMPARE(b.message(3).value("body"),b.message(2).value("body"));
        shot("resent");
        prefs->setProperty("reduced",false);
        end();
        begin(a,"return");
        type("password",password);
        enter();
        QTRY_COMPARE(a.state(),"online");
        QTRY_VERIFY(a.panel.conversations()->rowCount()>=2);
        QTRY_COMPARE(b.message(3).value("mark").toString(),"double");
        auto unread=[&]{
            auto *list=a.panel.conversations();
            for (int i=0;i<list->rowCount();++i) {
                const auto row=list->data(list->index(i),Qt::UserRole).toMap();
                if (row.value("room")==key) return row.value("unread").toInt();
            }
            return -1;
        };
        QTRY_COMPARE(unread(),1);
        shot("returned-session");
        const bool reopened=!a.panel.property("peer").toString().isEmpty();
        qInfo()<<"returned"<<a.panel.messages()->rowCount()<<reopened;
        shortcut(Qt::Key_K);
        QTRY_VERIFY(locate("filter") && locate("filter")->hasActiveFocus());
        type("filter","周末山行");
        QTRY_COMPARE(a.panel.conversations()->rowCount(),1);
        enter();
        QTRY_COMPARE(a.panel.property("peer").toString(),key);
        QTRY_COMPARE(a.panel.messages()->rowCount(),3);
        QCOMPARE(a.message(2).value("id").toString(),current);
        QCOMPARE(a.message(2).value("body").toString(),"返回时从南门走。");
        QTRY_VERIFY(b.message(3).value("mark")=="double" || b.message(3).value("mark")=="read");
        QCOMPARE(b.message(2).value("mark").toString(),"expired");
        QTRY_COMPARE(b.message(3).value("mark").toString(),"read");
        QTRY_COMPARE(unread(),0);
        shot("after-expiry");
        end();

        // 两端退出时都不应保留文件操作。
        begin(a,"leave-save");
        a.panel.select(b.id());
        QTRY_VERIFY(a.message(2).value("file").toBool());
        const auto earlier=a.message(2);
        qInfo()<<"old preview"<<earlier.value("fileVerified").toBool()<<!earlier.value("fileSource").toString().isEmpty();
        auto *stream=locate("conversationMessages");
        QVERIFY(stream);
        QVERIFY(stream->setProperty("follow",false));
        QVERIFY(QMetaObject::invokeMethod(stream,"positionViewAtBeginning"));
        QTRY_VERIFY(locate("messageBubble",nullptr,earlier.value("id").toString()));
        shot("reopened-files");
        auto *output=find("exportDialog");
        QVERIFY(output);
        QSignalSpy writes(output,SIGNAL(accepted()));
        QVERIFY(writes.isValid());
        QVERIFY(QMetaObject::invokeMethod(output,"suggest",Q_ARG(QVariant,QVariant(a.message(2)))));
        QTRY_VERIFY(output->property("visible").toBool());
        step.panels<<"exportDialog";
        a.panel.logout();
        QTRY_COMPARE(a.state(),"offline");
        const bool saving=output->property("visible").toBool();
        if (saving) QVERIFY(QMetaObject::invokeMethod(output,"close"));
        QCOMPARE(writes.count(),0);
        end();

        begin(b,"leave-picker");
        click("attachmentPicker");
        auto *input=find("chooseFile");
        QVERIFY(input);
        QTRY_VERIFY(input->property("visible").toBool());
        step.panels<<"chooseFile";
        QSignalSpy sends(input,SIGNAL(accepted()));
        QVERIFY(sends.isValid());
        b.panel.logout();
        QTRY_COMPARE(b.state(),"offline");
        const bool picking=input->property("visible").toBool();
        if (picking) QVERIFY(QMetaObject::invokeMethod(input,"close"));
        QCOMPARE(sends.count(),0);
        end();
        qInfo()<<"Pending at logout"<<saving<<picking;
        QVERIFY(!saving && !picking);
        QVERIFY(output->property("destination").toString().isEmpty());
        QVERIFY(output->property("message").toString().isEmpty());
        QVERIFY(input->property("target").toString().isEmpty());
        QCOMPARE(rows,0);
        QCOMPARE(peers,0);
        QCOMPARE(chats,0);
        QVERIFY(!selected && !reopened);
        QVERIFY(!earlier.value("fileVerified").toBool());
        QVERIFY(earlier.value("fileSource").toString().isEmpty());
        QVERIFY(earlier.value("filePreview").toString().isEmpty());
    }
private:
    QQuickItem *groupRow(QQuickItem *parent,bool group=true) const {
        for (auto *item:parent->childItems()) {
            if (!item->isVisible()) continue;
            if (item->objectName()=="conversationRow" && item->property("entry").toMap().value("group").toBool()==group) return item;
            if (auto *found=groupRow(item,group)) return found;
        }
        return nullptr;
    }
};

int main(int argc,char **argv) {
    configureFrames();
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QGuiApplication app(argc,argv);
    Journey journey;
    return QTest::qExec(&journey,argc,argv);
}
#include "journey.moc"
