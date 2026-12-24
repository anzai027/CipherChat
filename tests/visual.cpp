#include "guard.h"
#include "panel.h"
#include <QBuffer>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

// 只给测试窗口提供固定的合成资料。
class VisualTest : public QObject {
    Q_OBJECT
    QTemporaryDir temp;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<Guard> guard;
    QQmlApplicationEngine engine;
    QQuickWindow *view = nullptr;
    QQuickItem *stream = nullptr;
    QString folder;
    const QString room = "trail";
    const QString me = "cass";
    const QString lin = "lin";
    const QString yan = "yan";

    static QImage landscape() {
        QImage image(496,312,QImage::Format_RGB32);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient sky(0,0,0,240);
        sky.setColorAt(0,QColor("#84b8c5"));
        sky.setColorAt(0.6,QColor("#f9dfae"));
        sky.setColorAt(1,QColor("#e99674"));
        p.fillRect(image.rect(),sky);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#fff3cc"));
        p.drawEllipse(QPoint(337,114),43,43);
        auto range=[&](QString tint,QPolygon path) {
            p.setBrush(QColor(tint));
            p.drawPolygon(path);
        };
        range("#cb9282",{{0,230},{0,170},{80,115},{147,142},{235,110},{302,155},{357,139},{437,95},{496,122},{496,230}});
        range("#7f858b",{{0,196},{0,87},{48,113},{81,110},{190,170},{234,163},{315,188},{496,116},{496,203}});
        range("#406674",{{0,216},{0,147},{63,164},{93,153},{166,198},{345,181},{413,154},{453,160},{496,145},{496,217}});
        p.fillRect(QRect(0,203,496,109),QColor("#8cb6b1"));
        for (int i=0;i<16;++i) p.fillRect(QRect(300+i*11%38,209+i*6,12+i*71%45,2),QColor("#f9e9c1"));
        range("#21565a",{{0,248},{0,166},{62,190},{95,194},{123,210},{199,214},{225,236}});
        range("#153e47",{{0,312},{0,233},{97,248},{157,265},{259,277},{369,259},{496,214},{496,312}});
        for (const auto x:{13,42,85,103,409,435,454,489}) {
            const int y=x<200 ? 262 : 288;
            const int h=64+x*61%89;
            for (int i=0;i<4;++i)
                range("#123d43",{{x-12-i*4,y-h*2/3+i*h/5},{x,y-h+i*h/6},{x+12+i*4,y-h*2/3+i*h/5}});
        }
        return image;
    }

    static QString picture() {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        landscape().scaled(248,156,Qt::KeepAspectRatio,Qt::SmoothTransformation).save(&buffer,"PNG");
        return "data:image/png;base64,"+QString::fromLatin1(bytes.toBase64());
    }

    void seed() {
        auto &p=*panel;
        p.nick="许知夏";
        p.profile={{"account",me},{"name",p.nick},{"username","summer"},{"bio","周末去看山，也记录沿途的风。"}};
        p.roomsAvailable=p.filesAvailable=true;
        p.state="online";
        p.notice.clear();
        const auto now=QDateTime(QDate::currentDate(),QTime(15,42));
        auto person=[&](QString id,QString name,QString preview,bool live,int minutes,int count=0) {
            p.details[id]={{"account",id},{"name",name},{"username",id},{"online",live},{"bio","城市漫游与胶片摄影"}};
            p.names[id]=name;
            if (live) p.online.insert(id);
            p.statistics[id]=QVariantMap{{"last",now.addSecs(-minutes*60).toMSecsSinceEpoch()},
                {"unread",count},{"preview",preview},{"author",id},{"muted",id=="claire"}};
        };
        person(lin,"林小满","刚洗好的照片，发你看看",true,3,3);
        person(yan,"周言","好呀，周六见！",false,15);
        person("leo","Leo Chen","记得带上你的相机",true,34);
        person("claire","Claire","明天中午一起吃饭吗？",false,59,5);
        person("nan","南乔","[文件] 线路图.pdf",true,138);
        person("wang","王一禾","收到，谢谢啦",false,278);
        person("jade","小玉 Jade","等日落的时候再拍一张",true,436);
        person("jules","Julian Park","See you on Saturday.",false,1440);
        person("yu","余子墨","稍后把路线发给我吧",false,1650);
        auto sent=p.statistics.value("leo").toMap();
        sent["message"]="preview";
        sent["progress"]=3;
        sent["author"]=me;
        p.statistics["leo"]=sent;
        p.requests={QVariantMap{{"name","方澄"},{"account","cheng"},{"username","cheng"},{"incoming",true}},
                    QVariantMap{{"name","Lily Lu"},{"account","lily"},{"username","lily"},{"incoming",false}}};
        p.match={{"name","沈晨"},{"username","dawn"},{"account","dawn"}};
        p.blocks={QVariantMap{{"name","测试账号"},{"account","trial"},{"username","trial"}}};
        QVariantList members;
        for (const auto &id:{me,lin,yan,QString("leo")}) {
            auto row=id==me ? p.profile : p.details[id];
            row["role"]=id==me?"owner":id==lin?"admin":"member";
            row["trust"]="verified";
            members.append(row);
        }
        p.rooms[room]={{"name","周末山行计划"},{"room",room},{"joined",true},{"invited",false},{"members",members},
                       {"canSend",true},{"epoch",4},{"action","accept"}};
        p.groupStats[room]=QVariantMap{{"last",now.toMSecsSinceEpoch()},{"author",lin},
                                       {"preview","那就周六见！"},{"pinned",true}};
        p.rooms["film"]={{"name","城市摄影小组"},{"room","film"},{"joined",true},{"invited",false},
                         {"members",members.mid(0,3)},{"canSend",true},{"epoch",2}};
        p.groupStats["film"]=QVariantMap{{"last",now.addSecs(-480).toMSecsSinceEpoch()},
                                         {"author","leo"},{"preview","[图片] 海边.png"},{"unread",12}};
    }

    QVariantMap note(QString author,QString body,QString time,int index,QString mark="read") const {
        const auto &p=*panel;
        const auto mine=author==me;
        return {{"account",p.peer},{"mine",mine},{"sender",mine?p.nick:p.names.value(author)},
                {"author",author},{"id",QString("msg%1").arg(index)},{"body",body},
                {"stamp",QDateTime(QDate::currentDate(),QTime::fromString(time.right(5),"HH:mm")).toMSecsSinceEpoch()},
            {"time",time},{"mark",mine?mark:QString{}},{"status",mine?"已读":""}};
    }

    void conversation(bool group,bool files=false) {
        auto &p=*panel;
        p.peer=group?room:lin;
        p.roomSelected=group;
        p.trust=group?"":"verified";
        p.encrypted=!group;
        p.boundary.clear();
        p.incoming=0;
        p.history.clear();
        p.groupRows.clear();
        auto &rows=group?p.groupRows:p.history;
        const auto day=QDate::currentDate().toString("MM-dd ");
        auto say=[&](QString id,QString body,QString time) {
            rows.append(note(id,body,day+time,rows.size()));
        };
        say(lin,"周六天气很好，要不要一起去看日落？","15:30");
        say(lin,"我找到一条沿湖的路线。","15:30");
        say(me,"好啊！从哪个入口出发？","15:31");
        say(group?yan:lin,"从北门走，沿着湖边往西。\n到观景台大约四十分钟，回程可以坐接驳车。","15:32");
        say(me,"那我们四点半在北门集合吧","15:33");
        rows.last()["reply"]="msg3";
        say(me,"我带相机和三脚架。","15:33");
        say(group?"leo":lin,"我来带咖啡 ☕","15:35");
        say(lin,"那就周六见！","15:42");
        if (files) {
            say(lin,"暮色与湖.png","15:43");
            auto &image=rows.last();
            image["file"]=image["fileEnvelope"]=true;
            image["bytes"]=14682;
            image["media"]="image/png";
            const auto key=p.peer+"/"+image.value("id").toString();
            p.authenticatedFiles.insert(key);
            p.filePreviews.insert(key,picture());
            say(me,"环湖步道与集合地点.pdf","15:44");
            auto &file=rows.last();
            file["file"]=file["fileEnvelope"]=true;
            file["bytes"]=1426308;
            file["media"]="application/pdf";
        }
        p.refresh();
    }

    QObject *find(QString name) const { return view->findChild<QObject *>(name); }
    void shot(QString name) {
        if (folder.isEmpty()) return;
        QImage image;
        int stable=0;
        const auto settled=QTest::qWaitFor([&]{
            const auto frame=view->grabWindow();
            stable=!frame.isNull() && frame==image ? stable+1 : 0;
            image=frame;
            return stable>=3;
        },3000);
        QVERIFY2(settled,qPrintable(name));
        QVERIFY(image.save(folder+"/"+name+".png"));
        qInfo().noquote()<<name<<view->size()<<image.size()<<view->devicePixelRatio();
    }

    QList<QQuickItem *> bubbles() const {
        QList<QQuickItem *> items;
        const auto *content=stream->property("contentItem").value<QQuickItem *>();
        for (auto *line:content->childItems()) {
            if (line->objectName()!="messageRow" || !line->isVisible()) continue;
            auto *bubble=line->findChild<QQuickItem *>("messageBubble");
            if (!bubble) continue;
            const auto rect=bubble->mapRectToItem(stream,bubble->boundingRect());
            if (rect.bottom()>=0 && rect.top()<=stream->height()) items.append(bubble);
        }
        return items;
    }

    bool fits() const {
        const auto items=bubbles();
        if (items.isEmpty()) return false;
        for (auto *bubble:items) {
            const auto *words=bubble->findChild<QQuickItem *>("messageBody");
            const auto *time=bubble->findChild<QQuickItem *>("messageStamp");
            if (!words || !time) return false;
            const auto body=words->mapRectToItem(bubble,words->boundingRect());
            const auto stamp=time->mapRectToItem(bubble,time->boundingRect());
            const auto bounds=bubble->boundingRect().adjusted(-1,-1,1,1);
            if (body.intersects(stamp) || !bounds.contains(body) || !bounds.contains(stamp) ||
                words->property("contentWidth").toReal()>words->width()+1.5) return false;
            const auto box=bubble->mapRectToItem(stream,bubble->boundingRect());
            if (box.left()<-1 || box.right()>stream->width()+1) return false;
        }
        return true;
    }

    QVariantMap item(int n) const {
        const auto *model=panel->messages();
        return model->data(model->index(n),Qt::UserRole).toMap();
    }

private slots:
    void initTestCase() {
        QVERIFY(temp.isValid());
        QCoreApplication::setOrganizationName("CipherChatScenes");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        folder=qEnvironmentVariable("CIPHERCHAT_SCENES");
        if (!folder.isEmpty()) QVERIFY(QDir().mkpath(folder));
        guard=std::make_unique<Guard>(temp.filePath("lock"));
        panel=std::make_unique<Panel>(temp.filePath("device"),true);
        engine.rootContext()->setContextProperty("chat",panel.get());
        engine.rootContext()->setContextProperty("guard",guard.get());
        engine.rootContext()->setContextProperty("reducedMotion",false);
        engine.load(QUrl("qrc:/Chat.qml"));
        QCOMPARE(engine.rootObjects().size(),1);
        view=qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(view);
        view->resize(1280,720);
        view->setProperty("night",false);
        QVERIFY(QTest::qWaitForWindowExposed(view));
        stream=view->findChild<QQuickItem *>("conversationMessages");
        QVERIFY(stream);
        QTest::mouseMove(view,QPoint(1,1));
        qInfo()<<"platform"<<QGuiApplication::platformName()<<"renderer"<<view->rendererInterface()->graphicsApi()
               <<"scale"<<view->devicePixelRatio();
    }
    void art() {
        const auto path=temp.filePath("isolated");
        const auto image=temp.filePath("landscape.png");
        QVERIFY(landscape().save(image));
        QString url;
        {
            Art a(path);
            QCOMPARE(a.badge("p/1","沈小星",{}).value("text"),"小星");
            QCOMPARE(a.badge("p/1","Leo Chen",{}).value("text"),"LC");
            QCOMPARE(a.badge("p/1","方 Jade",{}).value("text"),"方J");
            QCOMPARE(a.badge("p/1","Lee","🌿").value("text"),"🌿");
            QCOMPARE(a.badge("p/1","沈小星",{}).value("tone"),a.badge("p/1","Claire",{}).value("tone"));
            QVERIFY(!a.replace("p/1",QUrl("https://example.invalid/image.png")).isEmpty());
            QVERIFY(a.replace("p/1",QUrl::fromLocalFile(image)).isEmpty());
            url=a.portrait("p/1");
            const auto png=QImage::fromData(QByteArray::fromBase64(url.section(',',1).toLatin1()));
            QCOMPARE(png.size(),QSize(192,192));
            QCOMPARE(qAlpha(png.pixel(0,0)),0);
            QCOMPARE(qAlpha(png.pixel(96,96)),255);
            QCOMPARE(a.portrait("g/1"),"");
            QVERIFY(a.wallpaper(0,false).isEmpty());
            QVERIFY(a.wallpaper(1,false)!=a.wallpaper(1,true));
        }
        Art b(path);
        QCOMPARE(b.portrait("p/1"),url);
        QVERIFY(b.replace("p/1",{}).isEmpty());
        QVERIFY(b.portrait("p/1").isEmpty());
    }
    void scenes() {
        shot("login");
        view->setProperty("signup",true);
        shot("register");
        view->setProperty("signup",false);
        seed();
        conversation(true);
        QTRY_COMPARE(stream->property("count").toInt(),8);
        QTRY_VERIFY(fits());
        shot("group");
        for (int i:{2,3,0}) {
            view->setProperty("wallpaper",i);
            shot("paper"+QString::number(i));
        }
        view->setProperty("wallpaper",1);
        view->setProperty("night",true);
        shot("night");
        for (int i:{2,3,0}) {
            view->setProperty("wallpaper",i);
            shot("dark"+QString::number(i));
        }
        view->setProperty("wallpaper",1);
        view->resize(800,600);
        QTRY_VERIFY(stream->property("atYEnd").toBool());
        QTRY_VERIFY(fits());
        shot("compact");
        view->resize(1280,720);
        view->setProperty("night",false);
        conversation(false);
        shot("direct");
        const auto image=temp.filePath("view.png");
        QVERIFY(landscape().save(image));
        QVERIFY(panel->images.replace("p/"+lin,QUrl::fromLocalFile(image)).isEmpty());
        shot("portrait");
        QVERIFY(panel->images.replace("p/"+lin,{}).isEmpty());
        conversation(true,true);
        shot("files");
        panel->quoteMessage("msg3",panel->groupRows.at(3).value("body").toString());
        find("composer")->setProperty("text","收到！我把路线存好了。");
        QTRY_VERIFY(stream->property("atYEnd").toBool());
        QTRY_VERIFY(fits());
        shot("reply");
        find("composer")->setProperty("text","");
        panel->quoteMessage({},{});
        QVERIFY(QMetaObject::invokeMethod(view,"showInfo"));
        QTRY_VERIFY(find("members")->property("opened").toBool());
        shot("members");
        QVERIFY(QMetaObject::invokeMethod(find("members"),"close"));
        QTRY_VERIFY(!find("members")->property("visible").toBool());
        view->setProperty("page","contacts");
        shot("contacts");
        view->setProperty("page","settings");
        shot("settings");
        view->setProperty("page","chat");
    }
    void layout() {
        seed();
        view->resize(800,600);
        view->setProperty("night",false);
        view->setProperty("page","chat");
        conversation(true);
        QVERIFY(!item(0).value("divider").toString().isEmpty());
        QVERIFY(item(0).value("joinedBelow").toBool());
        QVERIFY(item(1).value("joinedAbove").toBool());
        QVERIFY(!item(1).value("byline").toBool());
        QVERIFY(!item(2).value("joinedAbove").toBool());
        auto &p=*panel;
        auto &rows=p.groupRows;
        rows[1]["stamp"]=rows[0]["stamp"].toLongLong()+180001;
        p.refresh();
        QVERIFY(!item(1).value("joinedAbove").toBool());
        rows[1]["stamp"]=rows[0]["stamp"].toLongLong()+100;
        rows[1]["author"]=yan;
        p.refresh();
        QVERIFY(!item(1).value("joinedAbove").toBool());
        rows[1]["author"]=lin;
        p.incoming=4;
        p.refresh();
        QVERIFY(item(1).value("boundary").toBool());
        QVERIFY(!item(0).value("joinedBelow").toBool());
        QVERIFY(item(1).value("byline").toBool());
        rows[0]["stamp"]=QDateTime(QDate::currentDate().addDays(-1),QTime(23,59)).toMSecsSinceEpoch();
        rows[0]["time"]="23:59";
        p.refresh();
        QCOMPARE(item(0).value("divider"),QStringLiteral("昨天"));
        QCOMPARE(item(1).value("divider"),QStringLiteral("今天"));
        QTRY_VERIFY(fits());
        stream->setProperty("follow",false);
        QVERIFY(QMetaObject::invokeMethod(stream,"positionViewAtBeginning"));
        QTRY_VERIFY(stream->property("atYBeginning").toBool());
        shot("unread");
        auto *down=view->findChild<QQuickItem *>("downToLatest");
        QVERIFY(down && down->isVisible());
        QVERIFY(down->mapRectToItem(stream,down->boundingRect()).bottom()<=0);
        QTest::mouseClick(view,Qt::LeftButton,{},down->mapToScene(down->boundingRect().center()).toPoint());
        QTRY_VERIFY(stream->property("atYEnd").toBool());
        stream->setProperty("follow",true);
        conversation(false);
        p.history.clear();
        const auto date=QDate::currentDate().toString("MM-dd ");
        auto say=[&](QString who,QString body,QString mark="read",QString status="已读") {
            auto row=note(who,body,date+"15:42",p.history.size(),mark);
            row["status"]=status;
            p.history.append(row);
        };
        say(lin,"好");
        say(lin,"🌿  👋🏼  🏔️");
        say(me,QString("https://example.invalid/trail/")+QString(90,'Z'));
        say(me,"第一行\n第二行很长，标点和中文要自然换行。\n第三行");
        say(lin,QString(130,'W'));
        say(me,"明天见！");
        p.refresh();
        QTRY_VERIFY(fits());
        shot("wrap");
        auto *editor=view->findChild<QQuickItem *>("composer");
        QVERIFY(editor);
        editor->forceActiveFocus();
        editor->setProperty("text","明天见");
        editor->setProperty("cursorPosition",3);
        QTest::keyClick(view,Qt::Key_Return,Qt::ShiftModifier);
        QTRY_COMPARE(editor->property("text").toString(),QStringLiteral("明天见\n"));
        editor->setProperty("text",QStringLiteral("沿湖步道\n").repeated(12));
        QTRY_VERIFY(find("inputBar")->property("height").toReal()>=140 && find("inputBar")->property("height").toReal()<=147);
        shot("multiline");
        editor->setProperty("text","");
        p.history.clear();
        say(me,"集合点 A","saved","服务器已保存");
        say(me,"集合点 B","double","对方设备已解密");
        say(me,"集合点 C");
        say(me,"这条没发出去","failed","发送失败 · 无法建立会话");
        p.history.last()["retry"]=true;
        say(me,"确认中","unknown","送达结果未知 · 可重试");
        say(me,"上周的路线","expired","服务器密文已过期");
        say(me,"原设备","invalid","对方设备已更换 · 旧密文失效");
        p.refresh();
        QTRY_VERIFY(fits());
        shot("states");
        QSignalSpy resets(p.messages(),&QAbstractItemModel::modelReset);
        QSignalSpy inserts(p.messages(),&QAbstractItemModel::rowsInserted);
        QSignalSpy edits(p.messages(),&QAbstractItemModel::dataChanged);
        p.history[0]["mark"]="read";
        p.refresh();
        QCOMPARE(edits.count(),1);
        QCOMPARE(inserts.count(),0);
        QCOMPARE(resets.count(),0);
        p.append(lin,note(lin,"收到！","15:43",9));
        QCOMPARE(inserts.count(),1);
        QCOMPARE(resets.count(),0);
        p.history.prepend(note(lin,"较早的消息","15:11",10));
        p.refresh();
        QCOMPARE(inserts.count(),1);
        QCOMPARE(resets.count(),1);
        QTRY_VERIFY(fits());
        view->resize(1280,720);
        conversation(true,true);
        QTRY_VERIFY(fits());
    }
};
QTEST_MAIN(VisualTest)
#include "visual.moc"
