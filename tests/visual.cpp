#include <QInputMethodEvent>
#include "guard.h"
#include "frames.h"
#include "panel.h"
#include <QBuffer>
#include <QLineF>
#include <QPainter>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QScreen>
#include <QStyleHints>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>
#include <array>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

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
    int shown=0;
    const QString room = "trail";
    const QString me = "cass";
    const QString lin = "lin";
    const QString yan = "yan";

    static qint64 resident() {
#ifdef Q_OS_WIN
        PROCESS_MEMORY_COUNTERS info{};
        if (GetProcessMemoryInfo(GetCurrentProcess(),&info,sizeof(info))) return info.WorkingSetSize/1024;
#endif
        return -1;
    }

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

    static QByteArray picture() {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        landscape().scaled(248,156,Qt::KeepAspectRatio,Qt::SmoothTransformation).save(&buffer,"PNG");
        return bytes;
    }

    void seed() {
        auto &p=*panel;
        p.names.clear();
        p.details.clear();
        p.online.clear();
        p.rooms.clear();
        p.statistics.clear();
        p.groupStats.clear();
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

    void recap() {
        auto &p=*panel;
        auto &stats=p.roomSelected ? p.groupStats : p.statistics;
        const auto &rows=p.roomSelected ? p.groupRows : p.history;
        if (rows.isEmpty()) return;
        const auto &last=rows.last();
        auto entry=stats.value(p.peer).toMap();
        const auto mark=last.value("mark").toString();
        auto text=last.value("body").toString();
        if (last.value("file").toBool())
            text=(last.value("media").toString().startsWith("image/") ? "[图片] " : "[文件] ")+text;
        entry["last"]=last.value("stamp");
        entry["preview"]=text;
        entry["author"]=last.value("author");
        entry["message"]=last.value("mine").toBool() ? last.value("id").toString() : QString{};
        entry["progress"]=mark=="read" ? 3 : mark=="double" ? 2 : mark=="saved" ? 1 :
            mark=="expired" ? -1 : mark=="invalid" ? -2 : 0;
        entry["unread"]=0;
        stats[p.peer]=entry;
    }

    void conversation(bool group,bool files=false) {
        auto &p=*panel;
        stream->setProperty("follow",true);
        p.pages={};
        p.cursor=0;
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
            QVERIFY(p.filePreviews.insert(key,picture()));
            say(me,"环湖步道与集合地点.pdf","15:44");
            auto &file=rows.last();
            file["file"]=file["fileEnvelope"]=true;
            file["bytes"]=1426308;
            file["media"]="application/pdf";
        }
        recap();
        p.refresh();
    }

    QObject *find(QString name) const { return view->findChild<QObject *>(name); }
    void expose() {
        if (view->isExposed() && view->visibility()!=QWindow::Minimized) return;
        qInfo()<<"Restoring test window"<<view->visibility()<<view->size()<<view->contentItem()->size();
        view->showNormal();
        QVERIFY(QTest::qWaitForWindowExposed(view));
    }

    void size(int width,int height) {
        expose();
        view->resize(width,height);
        QTRY_COMPARE(view->size(),QSize(width,height));
        QTRY_COMPARE(view->contentItem()->size(),QSizeF(width,height));
    }

    void strokes(const QImage &image) {
        for (auto name:{"nav-chat","sendMessage"}) {
            auto *button=locate(name);
            QVERIFY(button);
            const auto scale=view->devicePixelRatio();
            const auto center=button->mapToScene(button->boundingRect().center())*scale;
            const int radius=qRound((button->property("size").toInt()/2+1)*scale);
            const auto frame=QRect(center.toPoint()-QPoint(radius,radius),QSize(2*radius,2*radius));
            QVERIFY(image.rect().contains(frame));
            const auto base=image.pixelColor(frame.topLeft());
            QRect bounds;
            QPoint tip;
            for (int y=frame.top();y<=frame.bottom();++y) for (int x=frame.left();x<=frame.right();++x) {
                auto ink=image.pixelColor(x,y);
                const int gap=qAbs(base.red()-ink.red())+qAbs(base.green()-ink.green())+qAbs(base.blue()-ink.blue());
                if (gap>60) {
                    if (x>tip.x()) tip=QPoint(x,y);
                    bounds|=QRect(x,y,1,1);
                }
            }
            if (bounds.height()<radius*1.3 || bounds.width()<radius*1.3)
                qInfo()<<"strokes"<<name<<frame<<bounds;
            QVERIFY2(bounds.height()>=radius*1.3 && bounds.width()>=radius*1.3,name);
            if (button->objectName()=="sendMessage") QVERIFY(tip.y()<frame.center().y());
        }
    }

    void shot(QString name) {
        if (QTest::currentTestFailed()) return;
        expose();
        QTRY_COMPARE(view->contentItem()->size(),QSizeF(view->size()));
        QImage image;
        int stable=0;
        int grabs=0;
        qint64 busy=0,gap=0,previous=0;
        QElapsedTimer elapsed;
        elapsed.start();
        const auto settled=QTest::qWaitFor([&]{
            const auto start=elapsed.elapsed();
            gap=qMax(gap,start-previous);
            const auto frame=view->grabWindow();
            previous=elapsed.elapsed();
            busy=qMax(busy,previous-start);
            ++grabs;
            stable=!frame.isNull() && frame==image ? stable+1 : 0;
            image=frame;
            return stable>=3;
        },3000);
        if (elapsed.elapsed()>650)
            qInfo()<<"capture"<<name<<grabs<<"grabs in"<<elapsed.elapsed()<<"ms, slowest grab"<<busy<<"ms, event gap"<<gap;
        if (!settled)
            qInfo()<<"Unstable"<<name<<grabs<<"grabs in"<<elapsed.elapsed()<<"ms"<<view->isActive()<<view->isExposed()<<image.size();
        QVERIFY2(settled,qPrintable(name));
        if (auto *paper=locate("backdrop");paper && !paper->property("source").toUrl().isEmpty())
            QCOMPARE(paper->property("status").toInt(),1);
        QCOMPARE(image.size(),view->size()*view->devicePixelRatio());
        if (!folder.isEmpty()) QVERIFY(image.save(folder+"/"+name+".png"));
        qInfo().noquote()<<name<<view->size()<<image.size()<<view->devicePixelRatio();
        if (name=="group" || name.endsWith("-light-direct") || name.endsWith("-dark-direct")) strokes(image);
    }

    void silhouette() {
        const auto *light=locate("summitLight");
        QVERIFY(light);
        const auto frame=view->grabWindow();
        QVERIFY(!frame.isNull());
        auto sample=[&](QPointF p) {
            const auto pixel=light->mapToScene(p)*view->devicePixelRatio();
            return frame.pixelColor(pixel.toPoint());
        };
        const auto top=sample({40,30}),base=sample({22,63});
        qInfo()<<"ridge"<<top<<base;
        QVERIFY(top.green()>base.green()+42);
        QVERIFY(top.red()>base.red()+65);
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
            if (bubble->property("file").toBool()) {
                const auto *info=bubble->findChild<QQuickItem *>("fileMeta");
                if (!info || !info->isVisible()) return false;
                const auto meta=info->mapRectToItem(bubble,info->boundingRect());
                if (meta.intersects(stamp) || !bounds.contains(meta) ||
                    info->property("contentWidth").toReal()>info->width()+1.5) return false;
            }
            const auto box=bubble->mapRectToItem(stream,bubble->boundingRect());
            if (box.left()<-1 || box.right()>stream->width()+1) return false;
        }
        return true;
    }

    QVariantMap item(int n) const {
        const auto *model=panel->messages();
        return model->data(model->index(n),Qt::UserRole).toMap();
    }

    QQuickItem *locate(const QString &name,QQuickItem *parent=nullptr) const {
        if (!parent) parent=view->contentItem();
        for (auto *item:parent->childItems()) {
            if (!item->isVisible()) continue;
            if (item->objectName()==name) return item;
            if (auto *child=locate(name,item)) return child;
        }
        return nullptr;
    }

    void escape(QObject *popup) {
        QVERIFY(popup);
        expose();
        if (!view->isActive()) {
            qInfo()<<"Restoring window focus before Esc"<<popup->objectName();
            view->requestActivate();
            QVERIFY(QTest::qWaitForWindowActive(view));
        }
        // 下拉框由所属控件接收按键。
        auto *owner=popup->property("focus").toBool() ? popup : popup->property("parent").value<QObject *>();
        QVERIFY(owner);
        QTRY_VERIFY2(owner->property("activeFocus").toBool(),qPrintable(popup->objectName()));
        QTest::keyClick(view,Qt::Key_Escape);
        QTRY_VERIFY(!popup->property("visible").toBool());
    }

    void click(QQuickItem *item) {
        QVERIFY(item);
        const auto point=item->mapToScene(item->boundingRect().center()).toPoint();
        QVERIFY2(view->contentItem()->contains(point),qPrintable(item->objectName()));
        QTest::mouseClick(view,Qt::LeftButton,{},point);
    }

    void context(QPoint point) {
        QContextMenuEvent menu(QContextMenuEvent::Mouse,point,view->mapToGlobal(point));
        QCoreApplication::sendEvent(view,&menu);
    }

    QQuickItem *bubble(QString id) const {
        for (auto *b:bubbles())
            if (b->property("note").toMap().value("id")==id) return b;
        return nullptr;
    }

    void drag(QMimeData &data) {
        const auto path=temp.filePath(QStringLiteral("沿湖步道.png"));
        const auto path2=temp.filePath(QStringLiteral("集合地点.txt"));
        QVERIFY(landscape().save(path));
        QFile file(path2);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("trail");
        file.close();
        data.setUrls({QUrl::fromLocalFile(path),QUrl::fromLocalFile(path2)});
        QDragEnterEvent enter(QPoint(40,60),Qt::CopyAction,&data,Qt::LeftButton,{});
        QCoreApplication::sendEvent(view,&enter);
        QVERIFY(enter.isAccepted());
    }

    void record(QString clip,int ms=720) {
        if (folder.isEmpty() || !qEnvironmentVariableIsSet("CIPHERCHAT_FILM")) return;
        const auto path=folder+"/frames/"+clip;
        QVERIFY(QDir().mkpath(path));
        QList<QPair<qint64,QImage>> frames;
        QElapsedTimer clock;
        clock.start();
        const auto done=QTest::qWaitFor([&]{
            const auto elapsed=clock.elapsed();
            if (elapsed>=ms && !frames.isEmpty()) return true;
            if (!frames.isEmpty() && elapsed-frames.last().first<20) return false;
            const auto image=view->grabWindow();
            if (!image.isNull() && (frames.isEmpty() || frames.last().second!=image))
                frames.append({elapsed,image});
            return false;
        },ms+3000);
        QVERIFY(done);
        const auto elapsed=clock.elapsed();
        for (const auto &frame:frames)
            QVERIFY(frame.second.save(path+"/"+QString::number(frame.first)+".png","PNG",87));
        QFile duration(path+"/elapsed.txt");
        QVERIFY(duration.open(QIODevice::WriteOnly));
        duration.write(QByteArray::number(elapsed));
        qInfo()<<"clip"<<clip<<frames.size()<<"unique frames in"<<elapsed<<"ms";
    }

    bool contained(QObject *popup) const {
        if (!popup || !popup->property("opened").toBool()) return false;
        const auto *content=popup->property("contentItem").value<QQuickItem *>();
        if (!content || !content->parentItem()) return false;
        const auto *frame=content->parentItem();
        const auto bounds=frame->mapRectToScene(frame->boundingRect());
        return bounds.width()>0 && bounds.height()>0 &&
               QRectF(-1,-1,view->width()+2,view->height()+2).contains(bounds);
    }

    void open(QString name,QString clip={}) {
        auto *popup=find(name);
        QVERIFY2(popup,qPrintable(name));
        QVERIFY(QMetaObject::invokeMethod(popup,"open"));
        if (!clip.isEmpty()) record(clip,410);
        QTRY_VERIFY2(contained(popup),qPrintable(name));
    }

    void configured(bool ready=true) {
        auto *prefs=find("connectionPreferences");
        QVERIFY(prefs);
        prefs->setProperty("mode","custom");
        prefs->setProperty("path",ready ? temp.filePath("scene-only.pem") : QString());
        QCOMPARE(view->property("certificate").toString().isEmpty(),!ready);
    }

public:
    static void initMain() { configureFrames(); }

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
        panel->bind(engine);
        engine.rootContext()->setContextProperty("guard",guard.get());
        engine.rootContext()->setContextProperty("reducedMotion",false);
        engine.load(QUrl("qrc:/Chat.qml"));
        QCOMPARE(engine.rootObjects().size(),1);
        view=qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(view);
        size(1280,720);
        view->setProperty("night",false);
        QVERIFY(QTest::qWaitForWindowExposed(view));
        view->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(view));
        stream=view->findChild<QQuickItem *>("conversationMessages");
        QVERIFY(stream);
        QTest::mouseMove(view,QPoint(1,1));
        connect(view,&QQuickWindow::frameSwapped,this,[this]{ ++shown; });
        qInfo()<<"platform"<<QGuiApplication::platformName()<<"renderer"<<view->rendererInterface()->graphicsApi()
               <<"scale"<<view->devicePixelRatio();
    }
    void cleanup() {
        if (!QTest::currentTestFailed()) return;
        qInfo()<<"Display"<<view->isExposed()<<view->isActive()<<view->visibility()<<"painted"<<shown;
        for (auto name:{"lockForm","changeDevice","alertSelectPopup","lockDurationPopup"}) {
            auto *popup=find(name);
            if (!popup || !popup->property("visible").toBool()) continue;
            qInfo()<<name<<popup->property("opened")<<popup->property("opacity")
                   <<popup->property("x")<<popup->property("y")<<popup->property("width")<<popup->property("height");
        }
        if (!folder.isEmpty() && qstrcmp(QTest::currentTestFunction(),"privacy")==0)
            view->grabWindow().save(folder+"/failure-"+QTest::currentDataTag()+".png");
    }
    void init() {
        shown=0;
        QTest::failOnWarning(QRegularExpression("^DelegateModel::cancel: index out range"));
        QTest::failOnWarning(QRegularExpression("Binding loop detected"));
        QTest::failOnWarning(QRegularExpression("^QQuickItem: Cannot set activeFocusOnTab"));
        QTest::failOnWarning(QRegularExpression(R"(^qrc:/.*\.qml:)"));
    }
    void options() {
        seed();
        size(1280,720);
        view->setProperty("night",false);
        view->setProperty("wallpaper",1);
        view->setProperty("page","chat");
        conversation(true,true);
        QTRY_VERIFY(locate("nav-settings"));
        QTRY_VERIFY(!find("nightSwitch") && !find("alertSelect"));
        click(locate("nav-settings"));
        QTRY_VERIFY(locate("nightSwitch") && locate("motionSwitch") && locate("wallpaper1"));
        shot("options-start");
        QPointer<QQuickItem> toggle=locate("nightSwitch");
        auto *motion=locate("motionSwitch");
        auto *sample=locate("wallpaper1");
        auto *theme=find("chatColors");
        QVERIFY(theme);
        auto *plain=locate("paperEdge",locate("wallpaper0"));
        auto *selected=locate("paperEdge",sample);
        QVERIFY(plain && selected);
        auto edges=[&] {
            QCOMPARE(QQmlProperty::read(plain,"border.color").value<QColor>(),theme->property("line").value<QColor>());
            QCOMPARE(QQmlProperty::read(selected,"border.color").value<QColor>(),theme->property("accent").value<QColor>());
        };
        edges();
        const auto x=locate("wallpaper0")->mapToScene({65,0}).toPoint().x();
        const QPoint pt(x,toggle->mapToScene(toggle->boundingRect().center()).toPoint().y());
        QTest::mouseMove(view,pt);
        QTRY_VERIFY(toggle->property("hovered").toBool());
        record("01-hover",340);
        shot("options-hover");
        QTest::mouseClick(view,Qt::LeftButton,{},pt);
        QTRY_VERIFY(view->property("night").toBool());
        edges();
        record("02-toggle",560);
        shot("options-clicked");
        const auto end=toggle->mapToScene({toggle->width()-30,toggle->height()/2}).toPoint();
        QTest::mouseClick(view,Qt::LeftButton,{},end);
        QTRY_VERIFY(!view->property("night").toBool());
        edges();
        QTest::mouseMove(view,{1,1});
        QVERIFY(locate("editProfile"));
        locate("editProfile")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(view,Qt::Key_Tab);
        QTRY_VERIFY(toggle->hasActiveFocus());
        QVERIFY(toggle->property("visualFocus").toBool());
        QTest::keyClick(view,Qt::Key_Space);
        QVERIFY(view->property("night").toBool());
        shot("options-focus");
        QTest::keyClick(view,Qt::Key_Space);
        QVERIFY(!view->property("night").toBool());
        QTest::keyClick(view,Qt::Key_Tab);
        QTRY_VERIFY(motion->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Backtab,Qt::ShiftModifier);
        QTRY_VERIFY(toggle->hasActiveFocus());
        const QPoint label(x,motion->mapToScene(motion->boundingRect().center()).toPoint().y());
        QTest::mouseClick(view,Qt::LeftButton,{},label);
        QVERIFY(view->property("simplified").toBool());
        QTest::mouseClick(view,Qt::LeftButton,{},label);
        QVERIFY(!view->property("simplified").toBool());
        engine.rootContext()->setContextProperty("reducedMotion",true);
        QTRY_VERIFY(!motion->isEnabled());
        QTest::mouseClick(view,Qt::LeftButton,{},label);
        QVERIFY(!find("localPreferences")->property("reduced").toBool());
        toggle->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(view,Qt::Key_Tab);
        QTRY_VERIFY(sample->hasActiveFocus());
        engine.rootContext()->setContextProperty("reducedMotion",false);
        QTRY_VERIFY(!view->property("simplified").toBool());
        QTest::mouseMove(view,{1,1});
        QTest::keyClick(view,Qt::Key_Backtab,Qt::ShiftModifier);
        QTRY_VERIFY(motion->hasActiveFocus());
        view->setProperty("wallpaper",0);
        QTest::keyClick(view,Qt::Key_Tab);
        QTRY_VERIFY(locate("wallpaper0")->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Up);
        QCOMPARE(view->property("wallpaper").toInt(),3);
        QVERIFY(locate("wallpaper3")->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Down);
        QCOMPARE(view->property("wallpaper").toInt(),0);
        QTest::keyClick(view,Qt::Key_Right);
        QCOMPARE(view->property("wallpaper").toInt(),1);
        QTest::keyClick(view,Qt::Key_Tab);
        QVERIFY(view->activeFocusItem());
        QVERIFY(!view->activeFocusItem()->objectName().startsWith("wallpaper"));
        QTest::keyClick(view,Qt::Key_Backtab,Qt::ShiftModifier);
        QTRY_VERIFY(sample->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Right);
        QTRY_COMPARE(view->property("wallpaper").toInt(),2);
        QVERIFY(locate("wallpaper2")->hasActiveFocus());
        QVERIFY(locate("wallpaper2")->property("checked").toBool());
        record("03-pick",360);
        shot("options-arrow");
        QTest::keyClick(view,Qt::Key_Left);
        QCOMPARE(view->property("wallpaper").toInt(),1);
        QVERIFY(sample->hasActiveFocus());
        view->setProperty("night",true);
        size(800,600);
        shot("options-narrow");
        QVERIFY(!find("alertSelect"));
        click(locate("privacyLink"));
        QTRY_VERIFY(locate("alertSelect") && !toggle);
        click(locate("securityLink"));
        QTRY_VERIFY(!find("alertSelect") && locate("advancedLink"));
        click(locate("advancedLink"));
        QTRY_VERIFY(locate("revealDevice"));
        click(locate("revealDevice"));
        QVERIFY(find("settings")->property("reveal").toBool());
        click(locate("nav-chat"));
        QTRY_VERIFY(!find("revealDevice") && !find("nightSwitch"));
        QVERIFY(!find("settings")->property("reveal").toBool());
        click(locate("nav-settings"));
        QTRY_VERIFY(locate("nightSwitch") && locate("wallpaper1"));
        QVERIFY(locate("nightSwitch")->property("checked").toBool());
        QVERIFY(locate("wallpaper1")->property("checked").toBool());
        click(locate("nav-chat"));
        QTRY_VERIFY(!find("nightSwitch"));
        size(1280,720);
        view->setProperty("night",false);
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
            QCOMPARE(a.badge("p/1","方Jade",{}).value("text"),"方J");
            QCOMPARE(a.badge("p/1","陈同学",{}).value("text"),"陈");
            QCOMPARE(a.badge("p/1","苏云老师",{}).value("text"),"苏云");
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
            auto *images=static_cast<QQuickImageProvider *>(engine.imageProvider("paper"));
        QVERIFY(images);
        QVERIFY(images->requestImage("4d",nullptr,{}).isNull());
        QVERIFY(images->requestImage("1l/x",nullptr,{}).isNull());
        QSize extent;
        auto load=[&](const QString &url) {
            return images->requestImage(url.section('/',-1),&extent,{});
        };
        QElapsedTimer timer;
        timer.start();
        const auto tile=a.wallpaper(1,false);
        const auto ink=load(tile);
        const auto elapsed=timer.nsecsElapsed();
        QCOMPARE(extent,QSize(1440,1440));
        QVERIFY(!ink.isNull());
        timer.restart();
        QCOMPARE(tile,a.wallpaper(1,false));
        const auto again=load(tile);
        const auto cached=timer.nsecsElapsed();
        QCOMPARE(ink.cacheKey(),again.cacheKey());
        qInfo()<<"tile-ms"<<elapsed/1e6<<"cached-ms"<<cached/1e6<<"characters"<<tile.size();
        QVERIFY(a.wallpaper(1,false)!=a.wallpaper(1,true));
        const QSize thumb(360,360);
        timer.restart();
        for (int style=1;style<=3;++style) {
            auto sample=images->requestImage(a.wallpaper(style,true).section('/',-1),&extent,thumb);
            QCOMPARE(sample.size(),thumb);
        }
        qInfo()<<"three previews-ms"<<timer.nsecsElapsed()/1e6;
        QVERIFY(ink!=load(a.wallpaper(1,true)));
        for (const int style:{2,3}) {
            QVERIFY(!load(a.wallpaper(style,false)).isNull());
            QCOMPARE(extent,QSize(720,720));
        }
        }
        Art b(path);
        QCOMPARE(b.portrait("p/1"),url);
        QVERIFY(b.replace("p/1",{}).isEmpty());
        QVERIFY(b.portrait("p/1").isEmpty());
    }
    void scenes() {
        size(1280,720);
        view->setProperty("page","login");
        panel->state="offline";
        emit panel->changed();
        configured(false);
        QVERIFY(!locate("password") && !locate("username"));
        shot("first-use");
        configured();
        QTRY_VERIFY(locate("password") && locate("username"));
        shot("login");
        silhouette();
        if (QTest::currentTestFailed()) return;
        view->setProperty("signup",true);
        shot("register");
        view->setProperty("night",true);
        shot("register-night");
        view->setProperty("signup",false);
        shot("login-night");
        silhouette();
        if (QTest::currentTestFailed()) return;
        view->setProperty("night",false);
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
        size(800,600);
        QTRY_VERIFY(stream->property("atYEnd").toBool());
        QTRY_VERIFY(fits());
        shot("compact");
        size(1280,720);
        view->setProperty("night",false);
        conversation(false);
        shot("direct");
        view->setProperty("night",true);
        shot("direct-night");
        view->setProperty("night",false);
        const auto image=temp.filePath("view.png");
        QVERIFY(landscape().save(image));
        QVERIFY(panel->images.replace("p/"+lin,QUrl::fromLocalFile(image)).isEmpty());
        shot("portrait");
        QVERIFY(panel->images.replace("p/"+lin,{}).isEmpty());
        conversation(true,true);
        shot("files");
        view->setProperty("night",true);
        shot("files-night");
        view->setProperty("night",false);
        panel->quoteMessage("msg3",panel->groupRows.at(3).value("body").toString());
        find("composer")->setProperty("text","收到！我把路线存好了。");
        QTRY_VERIFY(stream->property("atYEnd").toBool());
        QTRY_VERIFY(fits());
        shot("reply");
        QTRY_VERIFY(locate("replyLabel"));
        QCOMPARE(locate("replyLabel")->property("text").toString(),"回复 周言");
        QCOMPARE(panel->reference("msg3",true),"周言："+panel->groupRows.at(3).value("body").toString());
        QCOMPARE(panel->reference("missing",true),QStringLiteral("较早的消息"));
        const auto other=panel->groupRows.at(1);
        auto duplicate=other;
        duplicate["id"]="msg3";
        panel->groupRows.append(duplicate);
        QVERIFY(panel->recipientName().isEmpty());
        QCOMPARE(panel->reference("msg3",true),QStringLiteral("较早的消息"));
        panel->groupRows.removeLast();
        size(800,600);
        auto *draft=locate("composer");
        QVERIFY(draft);
        draft->forceActiveFocus();
        QTest::keyClick(view,Qt::Key_K,Qt::ControlModifier);
        QTRY_VERIFY(locate("filter")->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Escape);
        QTRY_VERIFY(draft->hasActiveFocus());
        shot("reply-compact");
        QTest::keyClick(view,Qt::Key_Escape);
        if (qEnvironmentVariableIsSet("CIPHERCHAT_REPLY")) record("00a-dismiss",410);
        QTRY_VERIFY(panel->quote.isEmpty() && !locate("replyLabel"));
        QCOMPARE(draft->property("text").toString(),"收到！我把路线存好了。");
        shot("reply-cancel");
        for (int i=0;i<3;++i) {
            QTRY_VERIFY(bubble("msg9"));
            auto *target=bubble("msg9");
            auto *start=i==0 ? locate("filter") : i==1 ? target->parentItem() : draft;
            QVERIFY(start && view->isActive());
            start->forceActiveFocus();
            QVERIFY(start->hasActiveFocus());
            auto *menu=target->findChild<QObject *>("messageMenu");
            QVERIFY(menu);
            context(target->mapToScene(target->boundingRect().center()).toPoint());
            if (i==0 && qEnvironmentVariableIsSet("CIPHERCHAT_REPLY")) record("00b-reply",450);
            QTRY_VERIFY(menu->property("opened").toBool());
            click(locate("chooseReply"));
            QTRY_VERIFY(!menu->property("visible").toBool());
            if (i==0 && qEnvironmentVariableIsSet("CIPHERCHAT_REPLY")) record("00c-compose",420);
            if (i==0) shot("menu-reply");
            qInfo()<<"after menu"<<i<<view->isActive()<<draft->hasActiveFocus();
            QTRY_VERIFY(draft->hasActiveFocus());
            QCOMPARE(panel->recipientName(),QString("我"));
            QTest::keyClick(view,Qt::Key_Escape);
            QTRY_VERIFY(panel->quote.isEmpty());
            QCOMPARE(draft->property("text").toString(),"收到！我把路线存好了。");
        }
        size(1280,720);
        draft->setProperty("text","");
        panel->quoteMessage({},{});
        QVERIFY(QMetaObject::invokeMethod(view,"showInfo"));
        QTRY_VERIFY(find("members")->property("opened").toBool());
        shot("members");
        view->setProperty("night",true);
        shot("members-night");
        view->setProperty("night",false);
        QVERIFY(QMetaObject::invokeMethod(find("members"),"close"));
        QTRY_VERIFY(!find("members")->property("visible").toBool());
        view->setProperty("page","contacts");
        find("findFriend")->setProperty("text","dawn");
        shot("contacts");
        view->setProperty("night",true);
        shot("contacts-night");
        view->setProperty("night",false);
        view->setProperty("page","settings");
        shot("settings");
        view->setProperty("night",true);
        shot("settings-night");
        view->setProperty("night",false);
        view->setProperty("page","chat");
    }
    void layout() {
        seed();
        size(800,600);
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
        QTRY_VERIFY(down && down->isVisible() && down->opacity()>0.95);
        QVERIFY(down->mapRectToItem(stream,down->boundingRect()).bottom()<=0);
        QVERIFY(view->contentItem()->contains(down->mapToScene(down->boundingRect().center())));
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
        recap();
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
        auto *send=find("sendMessage");
        QVERIFY(send && send->property("enabled").toBool());
        editor->setProperty("text","");
        QCOMPARE(send->property("enabled").toBool(),false);
        QCOMPARE(send->property("primary").toBool(),false);
        const auto plain=[&] {
            auto *base=send->property("background").value<QQuickItem *>();
            auto *colors=find("chatColors");
            return base && colors && send->property("tint").value<QColor>()==colors->property("icon").value<QColor>() &&
                   !send->property("enabled").toBool() && !send->property("primary").toBool() &&
                   send->property("opacity").toReal()<=0.53 && base->property("color").value<QColor>().alpha()==0;
        };
        QVERIFY(plain());
        editor->setProperty("text","  \n  ");
        QVERIFY(plain());
        editor->setProperty("text","明天见");
        QVERIFY(send->property("enabled").toBool());
        editor->setProperty("text","");
        QVERIFY(plain());
        if (qEnvironmentVariableIsSet("CIPHERCHAT_CLEAR")) record("07-clear",440);
        p.history.clear();
        say(me,"集合点 A","saved","服务器已保存");
        say(me,"集合点 B","double","对方设备已解密");
        say(me,"集合点 C");
        say(me,"这条没发出去","failed","发送失败 · 无法建立会话");
        p.history.last()["retry"]=true;
        say(me,"确认中","unknown","送达结果未知 · 可重试");
        say(me,"上周的路线","expired","服务器密文已过期");
        say(me,"原设备","invalid","对方设备已更换 · 旧密文失效");
        say(me,"要出发了","sending","等待确认");
        recap();
        p.refresh();
        QTRY_VERIFY(bubble("msg7") && bubble("msg7")->findChild<QQuickItem *>("receipt"));
        QCOMPARE(bubble("msg7")->findChild<QQuickItem *>("receipt")->property("mark").toString(),"sending");
        QTRY_VERIFY(fits());
        shot("states");
        QVERIFY(plain());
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
        size(1280,720);
        conversation(true,true);
        QTRY_VERIFY(fits());
    }
    void navigation() {
        seed();
        size(1024,680);
        view->setProperty("night",false);
        view->setProperty("page","chat");
        conversation(true,true);
        QTRY_VERIFY(stream->property("atYEnd").toBool() && bubble("msg9"));
        shot("media");
        record("01-start",520);
        auto *last=bubble("msg9");
        auto *download=locate("saveFileIcon",last);
        QVERIFY(download && download->isEnabled());
        QTest::mouseMove(view,download->mapToScene(download->boundingRect().center()).toPoint());
        QTRY_VERIFY(download->property("hovered").toBool());
        record("01a-save",350);
        QCOMPARE(download->property("symbol").toString(),QStringLiteral("download"));
        shot("file-action");
        QTest::mouseMove(view,QPoint(view->width()-1,view->height()-1));
        QTRY_VERIFY(!download->property("hovered").toBool());
        QTRY_COMPARE(download->property("symbol").toString(),QStringLiteral("file"));
        auto *menu=last->findChild<QObject *>("messageMenu");
        QVERIFY(menu);
        context(last->mapToScene(QPointF(10,10)).toPoint());
        record("02-message");
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(view,Qt::Key_Down);
        shot("bubble-menu");
        escape(menu);
        QTRY_VERIFY(locate("openImage"));
        click(locate("openImage"));
        record("03-photo");
        auto *preview=find("imageViewer");
        QVERIFY(preview);
        QTRY_VERIFY(preview->property("opened").toBool());
        shot("preview");
        auto *pixel=locate("previewPixels");
        QVERIFY(pixel);
        QCOMPARE(pixel->width(),qreal(pixel->property("sourceSize").toSize().width()));
        click(locate("zoomIn"));
        record("03a-zoom",460);
        QTRY_COMPARE(pixel->width(),qreal(pixel->property("sourceSize").toSize().width()*2));
        shot("zoom");
        click(locate("zoomOut"));
        record("03b-zoom",460);
        QTRY_COMPARE(pixel->width(),qreal(pixel->property("sourceSize").toSize().width()));
        QTest::keyClick(view,Qt::Key_Escape);
        record("04-close",450);
        QTRY_VERIFY(!preview->property("visible").toBool());
        QTRY_VERIFY(preview->property("dataUrl").toString().isEmpty());
        auto *tile=locate("conversationRow");
        QVERIFY(tile);
        auto *options=tile->findChild<QObject *>("conversationMenu");
        QVERIFY(options);
        context(tile->mapToScene(tile->boundingRect().center()).toPoint());
        record("05-list");
        QTRY_VERIFY(options->property("opened").toBool());
        shot("list-menu");
        QTest::mouseClick(view,Qt::LeftButton,{},QPoint(592,95));
        QTRY_VERIFY(!options->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(view,"showInfo"));
        record("06-members",850);
        QTRY_VERIFY(find("members")->property("opened").toBool());
        shot("group-drawer");
        QVERIFY(find("members")->property("activeFocus").toBool());
        QTest::keyClick(view,Qt::Key_Escape);
        record("07-slide",430);
        QTRY_VERIFY(!find("members")->property("visible").toBool());
        QMimeData data;
        drag(data);
        record("08-drag",660);
        shot("drag");
        QDropEvent drop(QPointF(40,60),Qt::CopyAction,&data,Qt::LeftButton,{});
        QCoreApplication::sendEvent(view,&drop);
        record("09-confirm",740);
        QVERIFY(drop.isAccepted());
        QTRY_VERIFY(find("confirmFiles")->property("opened").toBool());
        shot("confirm");
        escape(find("confirmFiles"));
        QVERIFY(!panel->fileBusy && panel->queue.isEmpty());
        conversation(false);
        record("10-switch",590);
        QVERIFY(QMetaObject::invokeMethod(view,"showInfo"));
        record("11-contact",820);
        QTRY_VERIFY(find("contactDetails")->property("opened").toBool());
        shot("person");
        escape(find("contactDetails"));
        view->setProperty("night",true);
        record("12-theme",760);
        shot("evening");
        auto &p=*panel;
        p.history.append(note(lin,"我们四点半见！","15:45",15));
        recap();
        p.refresh(true);
        record("13-arrival",630);
        p.history.append(note(me,"没问题，到时见！","15:46",16,"saved"));
        p.history.last()["status"]="服务器已保存";
        recap();
        p.refresh(true);
        record("14-send",530);
        p.history.last()["mark"]="double";
        p.history.last()["status"]="对方设备已解密";
        recap();
        p.refresh();
        if (auto *sent=bubble("msg16")) {
            auto *tick=sent->findChild<QQuickItem *>("secondTick");
            QVERIFY(tick);
            qInfo()<<"second initial"<<tick->isVisible()<<tick->opacity()<<"active"<<sent->property("animate");
        }
        record("15-received",460);
        p.history.last()["mark"]="read";
        p.history.last()["status"]="对方已读";
        recap();
        p.refresh();
        record("16-read",800);
        QTRY_VERIFY(stream->property("atYEnd").toBool());
        shot("delivered");
        view->setProperty("night",false);
        size(1280,720);
    }
    void menus() {
        seed();
        auto &p=*panel;
        size(800,600);
        view->setProperty("night",true);
        view->setProperty("page","chat");
        conversation(true,true);
        QTRY_VERIFY(fits() && stream->property("atYEnd").toBool());
        auto *last=bubble("msg9");
        QVERIFY(last);
        auto *menu=last->findChild<QObject *>("messageMenu");
        const auto corner=last->mapToScene(QPointF(last->width()-6,last->height()-10)).toPoint();
        context(corner);
        QTRY_VERIFY(contained(menu));
        shot("edge");
        escape(menu);
        click(locate("moreChat"));
        QTRY_VERIFY(contained(find("chatActions")));
        shot("top-menu");
        escape(find("chatActions"));
        open("members");
        click(locate("groupTools"));
        QTRY_VERIFY(contained(find("groupActions")));
        shot("group-menu");
        escape(find("groupActions"));
        escape(find("members"));
        auto *first=locate("conversationRow");
        QVERIFY(first);
        QQuickItem *tile=nullptr;
        for (auto *row:first->parentItem()->childItems())
            if (row->property("entry").toMap().value("account")==lin) tile=row;
        QVERIFY(tile);
        context(tile->mapToScene(tile->boundingRect().center()).toPoint());
        auto *list=tile->findChild<QObject *>("conversationMenu");
        QTRY_VERIFY(contained(list));
        QVERIFY(locate("markLocal"));
        shot("unread-menu");
        click(locate("clearLocal"));
        auto *clear=find("clearChat");
        QTRY_VERIFY(contained(clear));
        QCOMPARE(clear->property("key").toString(),"p/"+lin);
        QCOMPARE(p.peer,room);
        shot("clear");
        escape(clear);
        QCOMPARE(p.peer,room);
        QVERIFY(p.queue.isEmpty());
        size(1024,680);
        p.fileBusy=true;
        p.fraction=0.12;
        p.fileStatus="正在上传 12%";
        emit p.changed();
        QTRY_VERIFY(locate("progress"));
        QTRY_COMPARE(locate("progress")->property("amount").toReal(),0.12);
        QTRY_VERIFY(locate("saveFileIcon") && !locate("saveFileIcon")->isEnabled());
        QVERIFY(!find("exportDialog")->property("visible").toBool());
        shot("transfer-start");
        p.fraction=0.76;
        p.fileStatus="正在上传 76%";
        emit p.changed();
        record("17-upload",540);
        QTRY_COMPARE(locate("progress")->property("amount").toReal(),0.76);
        shot("transfer");
        p.fileBusy=false;
        p.fileRetry=true;
        p.fileStatus="传输中断，恢复连接后可以重试。";
        emit p.changed();
        shot("interrupted");
        QVERIFY(!locate("saveFileIcon")->isEnabled());
        p.fileRetry=false;
        p.dismissFile();
        QTRY_VERIFY(locate("saveFileIcon")->isEnabled());
        view->setProperty("night",false);
        size(1280,720);
    }
    void interrupts() {
        configured();
        seed();
        size(800,600);
        view->setProperty("page","chat");
        view->setProperty("night",false);
        auto &p=*panel;
        const auto secret=QUuid::createUuid().toString();
        QVERIFY(guard->configure({},secret,5,false));
        const auto restore=qScopeGuard([&]{
            if (guard->locked()) guard->unlock(secret);
            if (guard->enabled()) guard->configure(secret,{},0,true);
        });
        for (const auto &reason:QStringList{"offline","contacts","peer","lock"}) {
            p.state="online";
            p.notice.clear();
            view->setProperty("page","chat");
            conversation(false,true);
            QTRY_VERIFY(stream->isVisible() && fits() && bubble("msg9") && stream->property("atYEnd").toBool());
            auto *last=bubble("msg9");
            QPointer<QObject> menu=last->findChild<QObject *>("messageMenu");
            QVERIFY(menu);
            context(last->mapToScene(last->boundingRect().center()).toPoint());
            QTRY_VERIFY(contained(menu));
            QPointer<QQuickItem> reply=locate("chooseReply");
            QVERIFY(reply && reply->isEnabled());
            if (reason=="offline") {
                shot("active-menu");
                p.state="offline";
                emit p.changed();
                QVERIFY(!menu || !menu->property("visible").toBool());
                record("01-lost",420);
                shot("offline-menu");
            } else if (reason=="contacts") {
                view->setProperty("page","contacts");
                record("02-contacts",420);
                shot("contacts-menu");
            } else if (reason=="peer") {
                conversation(true);
                record("03-another",420);
                shot("another-menu");
            } else {
                guard->lock();
                QVERIFY(guard->locked());
            }
            QVERIFY(!reply || !reply->isVisible() || !reply->isEnabled());
            QTRY_VERIFY(!menu || !menu->property("visible").toBool());
            QVERIFY(!locate("chooseReply"));
            QVERIFY(!locate("copyMessage"));
            QVERIFY(p.quote.isEmpty());
        }
        QVERIFY(guard->unlock(secret));
        QVERIFY(guard->configure(secret,{},0,true));
        view->setProperty("page","chat");
        seed();
        conversation(false);
    }

    void privacy_data() {
        QTest::addColumn<QString>("menu");
        QTest::newRow("alerts")<<QString("alertSelect");
        QTest::newRow("lock")<<QString("lockDuration");
    }

    void privacy() {
        QFETCH(QString,menu);
        configured();
        seed();
        size(800,600);
        view->setProperty("page","settings");
        view->setProperty("night",false);
        conversation(false);
        QTRY_VERIFY(locate("privacyLink"));
        click(locate("privacyLink"));
        QTRY_VERIFY(locate("alertSelect"));
        const bool lock=menu=="lockDuration";
        auto *dialog=find("lockForm");
        QVERIFY(dialog);
        if (lock) {
            click(locate("configureLock"));
            QTRY_VERIFY(contained(dialog));
        }
        const QString label=lock ? "interval" : "notification";
        QTRY_VERIFY(locate(menu));
        click(locate(menu));
        QPointer<QObject> popup=find(menu+"Popup");
        QTRY_VERIFY(contained(popup));
        QSignalSpy hidden(popup,SIGNAL(closed()));
        QVERIFY(hidden.isValid());
        shot(label+"-open");
        panel->state="offline";
        emit panel->changed();
        const bool closed=hidden.count()==1 && (!popup || !popup->property("visible").toBool()) &&
                          !dialog->property("visible").toBool();
        record(lock ? "05-secret" : "04-alerts",440);
        shot(label+"-lost");
        const bool active=popup && popup->property("visible").toBool();
        const bool editing=dialog->property("visible").toBool();
        if (active) escape(popup);
        if (editing) escape(dialog);
        QVERIFY(!active);
        QVERIFY(!editing);
        QCOMPARE(hidden.count(),1);
        QVERIFY(closed);
        if (!lock) QTRY_VERIFY(!popup && !find(menu+"Popup"));
        QVERIFY(find("newSecret")->property("text").toString().isEmpty());
        QVERIFY(!guard->enabled());
        QVERIFY(!locate("configureLock"));
    }

    void caret() {
        configured();
        auto *field=find("password");
        QVERIFY(field);
        panel->state="offline";
        emit panel->changed();
        size(800,600);
        field->setProperty("focus",true);
        QTRY_VERIFY(field->property("activeFocus").toBool());
        QVERIFY(field->property("cursorVisible").toBool());
        shot("caret");
        const int flash=QGuiApplication::styleHints()->cursorFlashTime();
        qInfo()<<"caret window"<<flash<<view->isExposed()<<view->isActive();
        QElapsedTimer clock;
        clock.start();
        QSignalSpy spy(view,&QQuickWindow::frameSwapped);
        const bool changed=QTest::qWaitFor([&]{
            if (spy.size()>=6) return true;
            if (flash<2 || flash>2400) view->update();
            return false;
        },9500);
        qInfo()<<"caret swaps"<<spy.size()<<"elapsed"<<clock.elapsed();
        QVERIFY(changed);
    }

    void lockExit() {
        configured();
        seed();
        size(800,600);
        view->setProperty("page","settings");
        conversation(false);
        QTRY_VERIFY(locate("privacyLink"));
        click(locate("privacyLink"));
        QTRY_VERIFY(locate("configureLock"));
        const auto pin=QUuid::createUuid().toString();
        QVERIFY(guard->configure({},pin,5,false));
        const auto restore=qScopeGuard([&]{
            if (guard->enabled()) guard->configure(pin,{},0,true);
        });
        click(locate("configureLock"));
        QTRY_VERIFY(contained(find("lockForm")));
        find("oldSecret")->setProperty("text",pin);
        click(locate("replaceSecret"));
        QTRY_VERIFY(locate("newSecret"));
        find("newSecret")->setProperty("text",pin);
        find("repeatSecret")->setProperty("text",pin);
        click(locate("disableLock"));
        QTRY_VERIFY(contained(find("confirmUnlock")));
        panel->state="offline";
        emit panel->changed();
        QVERIFY(!find("confirmUnlock")->property("visible").toBool());
        QVERIFY(!find("lockForm")->property("visible").toBool());
        for (auto field:{"oldSecret","newSecret","repeatSecret"})
            QVERIFY(find(field)->property("text").toString().isEmpty());
        QVERIFY(guard->enabled());
        QCOMPARE(guard->interval(),5);
        QVERIFY(guard->configure(pin,{},0,true));
    }

    void mosaics() {
        auto &p=*panel;
        seed();
        size(1024,680);
        view->setProperty("page","chat");
        view->setProperty("night",false);
        auto check=[&](int count,bool details=false) {
            QList<QQuickItem *> badges;
            const auto collect=[&](auto &&visit,QQuickItem *item)->void {
                if (!item->isVisible()) return;
                if (item->objectName()=="groupBadge" && item->property("key").toString()=="g/"+room)
                    badges.append(item);
                for (auto *part:item->childItems()) visit(visit,part);
            };
            collect(collect,view->contentItem());
            QCOMPARE(badges.size(),details ? 3 : 2);
            for (auto *badge:badges) {
                QCOMPARE(badge->property("count").toInt(),qMin(4,count));
                QList<QPointF> centers;
                for (auto *part:badge->childItems()) {
                    if (!part->property("person").isValid() || !part->isVisible()) continue;
                    const auto center=part->position()+part->boundingRect().center();
                    const auto edge=part->width();
                    QVERIFY(edge>0);
                    QVERIFY(badge->boundingRect().contains(part->boundingRect().translated(part->position())));
                    // 中心六成留给缩写，不被其他圆盖住。
                    for (const auto &point:centers)
                        QVERIFY(QLineF(point,center).length()>=edge*0.8);
                    centers.append(center);
                    QVERIFY(!part->childItems().isEmpty());
                    QVERIFY(part->childItems().first()->property("tiny").toBool());
                }
                QCOMPARE(centers.size(),qMin(4,count));
            }
        };
        const auto all=p.rooms.value(room).value("members").toList();
        auto members=all;
        members.append(p.details["jade"]);
        members.append(p.details["jules"]);
        const auto now=QDateTime(QDate::currentDate(),QTime(15,18));
        auto add=[&](const QString &id,const QString &title,int count) {
            auto entry=p.rooms.value(room);
            entry["name"]=title;
            entry["room"]=id;
            entry["members"]=members.mid(0,count);
            p.rooms[id]=entry;
            p.groupStats[id]=QVariantMap{{"last",now.addSecs(-count*60).toMSecsSinceEpoch()},
                {"preview","明天见！"},{"author",lin},{"pinned",true}};
        };
        add("garden","花园读书会",4);
        add("lake","环湖小队",6);
        add("film","城市摄影小组",3);
        p.rooms[room]["members"]=all.mid(0,2);
        conversation(true);
        p.groupRows.resize(3);
        recap();
        p.refresh();
        QTRY_VERIFY(fits() && locate("openDetails"));
        shot("pair");
        check(2);
        click(locate("openDetails"));
        record("01-pair",510);
        auto *drawer=find("members");
        QVERIFY(drawer);
        QTRY_VERIFY(contained(drawer));
        shot("pair-members");
        check(2,true);
        for (int n:{3,4,6,2}) {
            p.rooms[room]["members"]=members.mid(0,n);
            p.refresh();
            QCOMPARE(p.group().value("faces").toList().size(),n);
            if (n==4) {
                view->setProperty("night",true);
                record("02-crowd",580);
            }
            shot("size-"+QString::number(n));
            check(n,true);
        }
        escape(drawer);
        const auto image=temp.filePath("trees.png");
        QVERIFY(landscape().save(image));
        QVERIFY(p.images.replace("p/"+me,QUrl::fromLocalFile(image)).isEmpty());
        shot("pair-portrait");
        check(2);
        QVERIFY(p.images.replace("g/"+room,QUrl::fromLocalFile(image)).isEmpty());
        shot("pair-custom");
        check(0);
        QVERIFY(p.images.replace("g/"+room,{}).isEmpty());
        QVERIFY(p.images.replace("p/"+me,{}).isEmpty());
        size(800,600);
        QTRY_VERIFY(fits());
        shot("pair-small");
        check(2);
        view->setProperty("night",false);
        size(1280,720);
    }

    void receipts() {
        auto &p=*panel;
        seed();
        size(800,600);
        view->setProperty("page","chat");
        view->setProperty("night",false);
        conversation(false);
        auto *dialog=find("delivery");
        QVERIFY(dialog);
        QVERIFY(!dialog->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(view,"showDelivery",Q_ARG(QVariant,QVariant("msg7"))));
        QVERIFY(!dialog->property("visible").toBool());
        auto details=[&](QString id,QString name) {
            QTRY_VERIFY(bubble(id));
            auto *line=bubble(id);
            auto *menu=line->findChild<QObject *>("messageMenu");
            QVERIFY(menu);
            context(line->mapToScene(QPointF(10,10)).toPoint());
            QTRY_VERIFY(contained(menu));
            auto *info=locate("openMessageInfo");
            QVERIFY(info);
            QCOMPARE(info->property("text").toString(),"消息详情");
            if (!name.isEmpty()) shot(name);
            click(info);
            if (qEnvironmentVariableIsSet("CIPHERCHAT_FILM"))
                qInfo()<<"Info opening"<<dialog->property("opacity")<<dialog->property("reveal");
            record(name.isEmpty() ? "05-group" : "03-details",800);
            QTRY_VERIFY(contained(dialog));
        };
        QTRY_VERIFY(fits() && bubble("msg5"));
        auto *receipt=bubble("msg5")->findChild<QQuickItem *>("receipt");
        QVERIFY(receipt);
        auto *tip=receipt->findChild<QObject *>("statusHint");
        QVERIFY(tip);
        const QList<QPair<QString,QString>> marks={{"sending","发送中"},{"saved","已发送"},{"double","已送达"},
            {"failed","发送失败"},{"unknown","等待确认"},{"expired","消息已过期"},{"invalid","设备已更换，消息已失效"},{"read","已读"}};
        for (const auto &[mark,label]:marks) {
            p.history[5]["mark"]=mark;
            p.refresh();
            QTRY_COMPARE(receipt->property("explanation").toString(),label);
            QVERIFY(!dialog->property("visible").toBool());
        }
        view->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(view));
        QTRY_VERIFY(stream->property("atYEnd").toBool() || stream->property("contentHeight").toReal()<=stream->height());
        auto *colors=find("chatColors");
        QVERIFY(colors);
        auto *header=locate("openDetails");
        QVERIFY(header);
        auto *surface=header->property("background").value<QQuickItem *>();
        QVERIFY(surface);
        const auto over=colors->property("over").value<QColor>();
        const auto paint=[&] {return surface->property("color").value<QColor>();};
        shot("receipt-ready");
        const auto title=header->mapToScene(header->boundingRect().center()).toPoint();
        QTest::mouseMove(view,title);
        QTRY_VERIFY(header->property("hovered").toBool());
        QTRY_COMPARE(paint(),over);
        shot("title-over");
        const auto point=receipt->mapToScene(receipt->boundingRect().center()).toPoint();
        QVERIFY(view->contentItem()->contains(point));
        QTest::mouseMove(view,point);
        record("01-hover",860);
        QTRY_COMPARE(paint().alpha(),0);
        QCOMPARE(paint().rgb(),over.rgb());
        QCOMPARE(receipt->mapToScene(receipt->boundingRect().center()).toPoint(),point);
        QTRY_VERIFY(tip->property("visible").toBool());
        shot("read-hint");
        click(receipt);
        QVERIFY(!dialog->property("visible").toBool());
        QTest::mouseMove(view,QPoint(2,2));
        QTRY_VERIFY(!tip->property("visible").toBool());
        record("02-bubble",390);
        details("msg5","info-menu");
        QTRY_VERIFY(contained(dialog));
        QTRY_VERIFY(locate("arrivedAt") && locate("readAt"));
        QCOMPARE(locate("arrivedAt")->property("text").toString(),"已送达");
        QCOMPARE(locate("readAt")->property("text").toString(),"已读");
        QVERIFY(locate("missingTime"));
        QCOMPARE(locate("missingTime")->property("text").toString(),"没有记录具体的送达和已读时间。");
        QVERIFY(find("dispatchTime")->property("text").toString().endsWith("15:33"));
        QVERIFY(p.targets.isEmpty());
        const auto tone=[&](const QString &mark) {
            const auto key=mark=="read" ? "read" : mark=="failed" || mark=="invalid" ? "danger" :
                mark=="unknown" ? "warning" : "muted";
            return colors->property(key).value<QColor>();
        };
        shot("private-info");
        QTRY_COMPARE(receipt->property("tint").value<QColor>(),tone("read"));
        for (const auto &[mark,label]:marks) {
            if (mark=="read" || mark=="double" || mark=="saved") continue;
            p.history[5]["mark"]=mark;
            p.refresh();
            QTRY_VERIFY(contained(dialog));
            QTRY_VERIFY(locate("arrivedAt"));
            QTRY_COMPARE(locate("arrivedAt")->property("text").toString(),label);
            QVERIFY(!locate("readAt") && !locate("missingTime"));
            QVERIFY(find("dispatchTime")->property("text").toString().startsWith("尝试发送"));
            QVERIFY(!p.messageInfo.value("delivered").toBool() && !p.messageInfo.value("read").toBool());
            QCOMPARE(receipt->property("tint").value<QColor>(),tone(mark));
            shot("info-"+mark);
        }
        p.history[5]["mark"]="read";
        p.refresh();
        escape(dialog);
        QVERIFY(p.messageInfo.isEmpty());
        p.history[5]["mark"]="saved";
        p.history[5].remove("stamp");
        p.refresh();
        QVERIFY(QMetaObject::invokeMethod(view,"showDelivery",Q_ARG(QVariant,QVariant("msg5"))));
        QTRY_VERIFY(contained(dialog));
        QVERIFY(find("dispatchTime")->property("text").toString().endsWith("时间未提供"));
        QCOMPARE(locate("arrivedAt")->property("text").toString(),"已发送");
        QCOMPARE(locate("readAt")->property("text").toString(),"尚未确认送达");
        QVERIFY(!locate("missingTime"));
        shot("info-saved");
        p.history[5]["mark"]="double";
        p.refresh();
        QTRY_COMPARE(locate("arrivedAt")->property("text").toString(),"已送达");
        QCOMPARE(locate("readAt")->property("text").toString(),"尚未确认已读");
        QVERIFY(locate("missingTime"));
        QCOMPARE(locate("missingTime")->property("text").toString(),"没有记录具体的送达时间。");
        shot("info-delivered");
        escape(dialog);
        conversation(false,true);
        QTRY_VERIFY(bubble("msg9") && stream->property("atYEnd").toBool());
        QVERIFY(QMetaObject::invokeMethod(view,"showDelivery",Q_ARG(QVariant,QVariant("msg9"))));
        QTRY_VERIFY(contained(dialog));
        QVERIFY(locate("fileReceipt") && locate("missingTime"));
        QCOMPARE(locate("fileReceipt")->property("text").toString(),"无法确认对方是否已下载。");
        QCOMPARE(locate("arrivedAt")->property("text").toString(),"已送达");
        QCOMPARE(locate("readAt")->property("text").toString(),"已读");
        QVERIFY(!item(9).value("fileVerified").toBool());
        shot("info-file");
        escape(dialog);
        conversation(true,true);
        auto &file=p.groupRows.last();
        file["mark"]="invalid";
        QVariantList list;
        const QStringList members{lin,yan,"leo","wang","jade"};
        for (const int i:{3,0,2,1,4}) {
            list.append(QVariantMap{{"id","test"+QString::number(i)},{"account",members[i]},
                                    {"progress",i==4 ? -3 : 3-i}});
        }
        file["targets"]=list;
        recap();
        p.refresh();
        view->setProperty("night",true);
        QTRY_VERIFY(fits() && bubble("msg9") && stream->property("atYEnd").toBool());
        record("04-evening");
        details("msg9","");
        QTRY_VERIFY(contained(dialog));
        QVERIFY(find("fileReceipt")->property("visible").toBool());
        QCOMPARE(p.targets.size(),5);
        for (int i=0;i<5;++i) {
            const auto recipient=p.targets[i].toMap();
            QCOMPARE(recipient.value("rank").toInt(),QList<int>({0,1,2,2,3})[i]);
            QVERIFY(!recipient.value("name").toString().isEmpty());
        }
        auto *listview=locate("recipientList");
        QVERIFY(listview);
        QTRY_VERIFY(listview->property("contentHeight").toReal()<=listview->height()+1);
        const auto retry=locate("retryRecipient");
        QVERIFY(retry && retry->isEnabled());
        QCOMPARE(retry->property("symbol").toString(),"sync");
        QVERIFY(retry->property("text").toString().contains("重试发送给"));
        shot("group-info");
        view->setProperty("night",false);
        shot("group-light");
        conversation(false);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(p.targets.isEmpty() && p.messageInfo.isEmpty());
        size(1280,720);
    }
    void alerts() {
        configured();
        seed();
        auto &p=*panel;
        size(800,600);
        view->setProperty("night",false);
        view->setProperty("page","chat");
        conversation(false);
        QSignalSpy feedback(&p,&Panel::feedback);
        p.report("contact_updated");
        p.report("read_pending");
        QCOMPARE(feedback.count(),0);
        auto *alert=find("safetyAlert");
        QVERIFY(alert);
        QVERIFY(!alert->property("visible").toBool());
        p.report("decrypt_failed");
        p.report("contact_updated");
        p.report("group_identity_or_history_conflict");
        p.report("decrypt_failed");
        QTRY_VERIFY(alert->property("visible").toBool());
        QCOMPARE(p.warnings.size(),2);
        QVERIFY(p.warning().contains("消息未通过验证"));
        record("09-warning",420);
        shot("message-risk");
        click(locate("acknowledge"));
        QTRY_VERIFY(p.warning().contains("群成员"));
        shot("group-risk");
        click(locate("acknowledge"));
        QTRY_VERIFY(!alert->property("visible").toBool());
        QMetaObject::invokeMethod(p.worker,[&p]{ emit p.wire->fileComplete({},"blob_authentication"); });
        QTRY_VERIFY(alert->property("visible").toBool());
        QVERIFY(p.warning().contains("文件验证失败"));
        QVERIFY(p.fileStatus.isEmpty());
        view->setProperty("night",true);
        shot("file-risk");
        click(locate("acknowledge"));
        p.fileMessage=p.peer+"/msg8";
        p.authenticatedFiles.remove(p.fileMessage);
        QMetaObject::invokeMethod(p.worker,[&p]{ emit p.wire->fileComplete("authenticated",{}); });
        QTRY_COMPARE(feedback.count(),1);
        QVERIFY(p.fileStatus.isEmpty());
        QTRY_VERIFY(locate("feedback"));
        record("10-saved",560);
        shot("saved");
        auto rect=[](const QQuickItem *item) {
            return item ? item->mapRectToScene(item->boundingRect()) : QRectF{};
        };
        auto *tip=locate("feedback");
        QTRY_VERIFY(tip && tip->property("docked").toBool());
        QTRY_VERIFY(rect(locate("chatHeader")).contains(rect(tip)));
        QVERIFY(!rect(tip).intersects(rect(locate("moreChat"))));
        QVERIFY(!rect(tip).intersects(rect(locate("openDetails"))));
        emit p.feedback("这条消息太长了，未能发出。请分几条发送，或将内容保存为文件后发送。");
        QTRY_VERIFY(!tip->property("docked").toBool() && tip->isVisible());
        QTRY_VERIFY(!rect(tip).intersects(rect(stream)) && !rect(tip).intersects(rect(locate("inputBar"))));
        QTRY_VERIFY(fits() && stream->property("atYEnd").toBool());
        record("10a-long",400);
        shot("long-notice");
        tip->setProperty("text","");
        conversation(false,true);
        QTRY_VERIFY(bubble("msg8") && stream->property("atYEnd").toBool());
        auto *meta=locate("fileMeta",bubble("msg8"));
        QVERIFY(meta && meta->property("text").toString().contains("已保存到本机"));
        p.fileMessage=p.peer+"/msg8";
        QMetaObject::invokeMethod(p.worker,[&p]{ emit p.wire->fileComplete("authenticated",{}); });
        QTRY_COMPARE(feedback.count(),3);
        QTRY_VERIFY(tip->isVisible() && tip->property("docked").toBool());
        QCOMPARE(tip->property("text").toString(),QStringLiteral("已另存一份"));
        QTRY_VERIFY(rect(locate("chatHeader")).contains(rect(tip)));
        shot("saved-again");
        tip->setProperty("text","");
        const auto area=rect(stream);
        const auto last=rect(bubble("msg8"));
        QVERIFY(!last.isEmpty());
        emit p.banner("林小满 · [附件]");
        QTRY_VERIFY(tip->isVisible() && tip->property("notification").toBool());
        record("10b-banner",380);
        shot("background-note");
        QCOMPARE(rect(stream),area);
        QCOMPARE(rect(bubble("msg8")),last);
        QVERIFY(rect(locate("chatHeader")).contains(rect(tip)));
        QVERIFY(!rect(tip).intersects(rect(locate("openDetails"))));
        emit p.banner("夏日项目讨论小组 · 图册已经整理好了。\n发来了一条很长的消息，明天一起看。");
        shot("background-preview");
        QCOMPARE(rect(stream),area);
        QCOMPARE(rect(bubble("msg8")),last);
        QVERIFY(rect(locate("chatHeader")).contains(rect(tip)));
        QVERIFY(!rect(tip).intersects(rect(locate("moreChat"))));
        QVERIFY(!rect(tip).intersects(rect(locate("openDetails"))));
        QCOMPARE(tip->property("lineCount").toInt(),1);
        tip->setProperty("text","");
        record("10c-return",380);
        shot("return-chat");
        QTRY_COMPARE(rect(stream),area);
        QTRY_COMPARE(rect(bubble("msg8")),last);
        p.authenticatedFiles.remove(p.peer+"/msg8");
        p.refresh();
        QTRY_VERIFY(!item(8).value("fileVerified").toBool());
        view->showMinimized();
        QTRY_COMPARE(view->visibility(),QWindow::Minimized);
        QTRY_VERIFY(!view->isActive());
        p.fileMessage=p.peer+"/msg8";
        QMetaObject::invokeMethod(p.worker,[&p]{ emit p.wire->fileComplete("authenticated",{}); });
        QTRY_COMPARE(feedback.count(),4);
        QCOMPARE(tip->property("text").toString(),QStringLiteral("已保存到本机"));
        QVERIFY(item(8).value("fileVerified").toBool());
        expose();
        view->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(view));
        QTRY_VERIFY(fits() && stream->property("atYEnd").toBool());
        QTRY_VERIFY(!tip->isVisible());
        shot("back-active");
        tip->setProperty("text","");
        p.state="connecting";
        p.notice="reconnecting";
        emit p.changed();
        QTRY_VERIFY(locate("stopReconnect"));
        QVERIFY(!locate("password") && !locate("username"));
        auto *prefs=find("localPreferences");
        auto *icon=locate("reconnectIcon");
        QVERIFY(prefs && icon);
        QTRY_VERIFY(icon->rotation()>1);
        record("11-rejoin",880);
        prefs->setProperty("reduced",true);
        QTRY_COMPARE(icon->rotation(),0.);
        shot("reconnect");
        prefs->setProperty("reduced",false);
        p.state="offline";
        p.notice="account_device_conflict";
        emit p.changed();
        shot("device-risk");
        p.notice="internal_test_code_999";
        emit p.changed();
        QVERIFY(!p.problem().contains("internal_test_code"));
        p.notice.clear();
        view->setProperty("night",false);
        seed();
        conversation(true);
    }

    void paging() {
        seed();
        size(1024,680);
        view->setProperty("night",false);
        view->setProperty("page","chat");
        conversation(true);
        auto &p=*panel;
        const auto start=QDateTime(QDate::currentDate(),QTime(10,30));
        const QStringList words{"我们到北门了","刚下地铁，马上到","从这里走吗？","沿着湖边往西走就可以了。","路边开了许多小花","好啊，拍下来看看","靠窗那排视野很好，能看到湖边。","收到！"};
        auto page=[&](int first) {
            QList<QVariantMap> rows;
            for (int i=first;i<first+60;++i) {
                const auto stamp=start.addSecs(i*30);
                const auto author=(i%8==0 || i%8==4) ? yan : (i%2 ? me : lin);
                auto row=note(author,words.at(i%words.size()),stamp.toString("MM-dd HH:mm"),i,"saved");
                row["stamp"]=stamp.toMSecsSinceEpoch();
                rows.append(row);
            }
            return rows;
        };
        auto &latest=p.groupRows;
        latest=page(240);
        p.cursor=241;
        p.refresh();
        stream->setProperty("follow",false);
        QVERIFY(QMetaObject::invokeMethod(stream,"positionViewAtBeginning"));
        QTRY_VERIFY(stream->property("atYBeginning").toBool() && bubble("msg240"));
        shot("page");
        const auto offset=[&] {
            const auto *item=bubble("msg240");
            return item ? item->mapToItem(stream,QPointF()).y() : -1000.;
        };
        const auto point=offset();
        QSignalSpy additions(p.messages(),&QAbstractItemModel::rowsInserted);
        p.prepend(181,page(180));
        const auto immediate=view->grabWindow();
        QVERIFY(!immediate.isNull());
        qInfo()<<"initial offset"<<offset();
        QVERIFY(qAbs(point-offset())<=1);
        record("01-older",440);
        shot("earlier");
        qInfo()<<"reading offset"<<point<<offset();
        QTRY_VERIFY(qAbs(point-offset())<=1);
        latest.last()["mark"]="read";
        p.refresh(true);
        shot("progress");
        qInfo()<<"after receipt"<<offset()<<"rows"<<p.messages()->rowCount();
        QCOMPARE(p.messages()->rowCount(),120);
        QCOMPARE(item(119).value("mark").toString(),QString("read"));
        QCOMPARE(additions.size(),0);
        QVERIFY(qAbs(point-offset())<=1);
        p.prepend(181,page(180));
        QCOMPARE(p.messages()->rowCount(),120);
        latest=page(241);
        latest.last()["body"]="大家先上山，我在湖边等你们。";
        p.cursor=242;
        p.refresh(true);
        QTRY_COMPARE(p.messages()->rowCount(),121);
        QCOMPARE(additions.size(),1);
        QCOMPARE(item(120).value("id").toString(),QStringLiteral("msg300"));
        QTRY_VERIFY(qAbs(point-offset())<=1);
        shot("reading");
        p.groupDetails("msg181");
        QVERIFY(!p.messageInfo.isEmpty());
        p.groupDetails({});
        QCOMPARE(p.reference("msg181"),words.at(181%8));
        QVERIFY(QMetaObject::invokeMethod(stream,"positionViewAtBeginning"));
        QTRY_VERIFY(stream->property("atYBeginning").toBool() && bubble("msg180"));
        shot("second-page");
        auto earlier=bubble("msg180")->mapToItem(stream,QPointF()).y();
        p.prepend(121,page(120));
        QCOMPARE(p.messages()->rowCount(),180);
        QVERIFY(p.detached());
        QCOMPARE(additions.size(),1);
        QTRY_VERIFY(bubble("msg180"));
        shot("third-page");
        QVERIFY(bubble("msg180"));
        const auto restored=bubble("msg180")->mapToItem(stream,QPointF()).y();
        qInfo()<<"next offset"<<earlier<<restored;
        QVERIFY(qAbs(earlier-restored)<=1);
        QVERIFY(QMetaObject::invokeMethod(stream,"positionViewAtEnd"));
        QTRY_VERIFY(stream->property("atYEnd").toBool());
        shot("past");
        auto *down=locate("latestHistory");
        QVERIFY(down && down->isEnabled() && down->opacity()>0.95);
        QVERIFY(down->mapRectToItem(stream,down->boundingRect()).top()>=stream->height());
        QVERIFY(view->contentItem()->boundingRect().contains(down->mapRectToScene(down->boundingRect())));
        click(down);
        record("02-latest",420);
        QTRY_VERIFY(!p.detached() && stream->property("atYEnd").toBool() && bubble("msg300"));
        QCOMPARE(p.messages()->rowCount(),60);
        QCOMPARE(p.cursor,242);
        QCOMPARE(additions.size(),1);
        shot("now");

        conversation(false);
        p.history=page(240);
        p.cursor=241;
        p.refresh();
        for (int i=4;i>=0;--i) p.prepend(i*60+1,page(i*60));
        QCOMPARE(p.messages()->rowCount(),300);
        QCOMPARE(p.history.size(),60);
        QCOMPARE(item(0).value("id").toString(),QStringLiteral("msg0"));
        QVERIFY(p.wire);
        QVERIFY(QMetaObject::invokeMethod(p.wire,[&p]{emit p.wire->read("msg171");}));
        QTRY_COMPARE(item(171).value("mark").toString(),QStringLiteral("read"));
        p.history.last()["mark"]="double";
        p.refresh();
        QCOMPARE(item(299).value("mark").toString(),QStringLiteral("double"));
        p.latestHistory();
        QCOMPARE(p.messages()->rowCount(),60);
        p.cursor=0;
        p.refresh();
    }

    void downloads() {
        configured();
        seed();
        auto &p=*panel;
        size(1024,680);
        view->setProperty("page","chat");
        view->setProperty("night",false);
        conversation(false);
        p.history.clear();
        p.authenticatedFiles.clear();
        p.history.append(note(me,"两份文件都发给你了。","15:42",0));
        for (const auto &name:{"集合地点.txt","沿途补给.txt"}) {
            auto file=note(lin,name,"15:43",int(p.history.size()));
            file["file"]=file["fileEnvelope"]=true;
            file["media"]="text/plain";
            file["bytes"]=16;
            p.history.append(file);
        }
        recap();
        p.refresh();
        QTRY_VERIFY(fits() && bubble("msg1") && bubble("msg2"));
        shot("download-ready");
        record("00-files",450);
        QPointer<QQuickItem> button=locate("saveFileIcon",bubble("msg1"));
        QVERIFY(button && button->isEnabled());
        auto center=[&]{
            return button ? button->mapToScene(button->boundingRect().center()) : QPointF(-1,-1);
        };
        const auto before=center();
        const auto height=stream->height();
        QSignalSpy shifts(stream,&QQuickItem::heightChanged);
        int frames=0;
        qreal movement=0;
        QObject monitor;
        const auto trace=connect(view,&QQuickWindow::afterAnimating,&monitor,[&]{
            ++frames;
            movement=qMax(movement,QLineF(before,center()).length());
        });
        p.fileBusy=true;
        p.fraction=0.24;
        p.fileStatus="下载 24%";
        emit p.changed();
        QVERIFY(button && !button->isEnabled());
        QTRY_VERIFY(locate("progress") && locate("progress")->property("amount").toReal()==0.24);
        shot("download-active");
        const auto during=center();
        const auto active=stream->height();
        p.fraction=0.87;
        p.fileStatus="下载 87%";
        emit p.changed();
        record("01-download",440);
        QTRY_VERIFY(locate("progress") && locate("progress")->property("amount").toReal()==0.87);
        shot("download-almost");
        p.fileBusy=false;
        p.fileStatus.clear();
        p.authenticatedFiles.insert(lin+"/msg2");
        p.refresh();
        // 立即使用按钮恢复可用时的原坐标。
        QVERIFY(button && button->isEnabled());
        const auto ready=center();
        const auto point=ready.toPoint();
        QVERIFY(button->contains(button->mapFromScene(point)));
        QTest::mouseMove(view,point);
        const auto moved=center();
        record("02-finish",430);
        shot("download-next");
        disconnect(trace);
        qInfo()<<"save centers"<<before<<during<<ready<<moved<<center()
               <<"list heights"<<height<<active<<stream->height()<<"resizes"<<shifts.size()
               <<"frames"<<frames<<"max shift"<<movement;
        QVERIFY(button && button->contains(button->mapFromScene(point)));
        QCOMPARE(center(),before);
        QCOMPARE(during,before);
        QCOMPARE(ready,before);
        QCOMPARE(moved,before);
        QCOMPARE(shifts.size(),0);
        QVERIFY(frames>0);
        QCOMPARE(movement,qreal(0));
        QCOMPARE(active,height);
        QCOMPARE(stream->height(),height);
        QVERIFY(!locate("progress") && !locate("transfer"));
        QVERIFY(!item(1).value("fileVerified").toBool() && item(2).value("fileVerified").toBool());
        QVERIFY(fits());
        QTRY_VERIFY(button && button->property("hovered").toBool());
        QCOMPARE(button->property("symbol").toString(),"download");
        record("02a-finished",550);
        QTest::mouseMove(view,QPoint(1,1));
        size(700,520);
        view->setProperty("night",true);
        conversation(true,true);
        QTRY_VERIFY(fits() && stream->property("atYEnd").toBool());
        shot("download-room");
        auto rect=[](const QQuickItem *item) {
            return item ? item->mapRectToScene(item->boundingRect()) : QRectF{};
        };
        const auto area=rect(stream);
        const auto last=rect(bubble("msg9"));
        QVERIFY(!last.isEmpty());
        p.fileBusy=true;
        p.fraction=-1;
        p.fileStatus="正在检查文件…";
        emit p.changed();
        QTRY_VERIFY(locate("progress"));
        record("03-checking",735);
        engine.rootContext()->setContextProperty("reducedMotion",true);
        shot("download-checking");
        auto *stop=locate("stopTransfer");
        const auto header=rect(locate("chatHeader"));
        QVERIFY(stop && stop->isEnabled() && header.contains(rect(stop)));
        QVERIFY(header.contains(rect(locate("fileCaption"))));
        QVERIFY(header.contains(rect(locate("progress"))));
        const auto segment=rect(locate("progress"));
        QVERIFY(segment.left()>header.left() && segment.right()<header.right());
        QVERIFY(qAbs(segment.center().x()-header.center().x())<1);
        QCOMPARE(rect(stream),area);
        QCOMPARE(rect(bubble("msg9")),last);
        emit p.banner("林小满 · 另一条会话发来了新消息");
        QTRY_VERIFY(locate("feedback"));
        shot("download-banner");
        const auto tip=rect(locate("feedback"));
        QVERIFY(!tip.isEmpty() && header.contains(tip));
        QVERIFY(!tip.intersects(rect(stop)) && !tip.intersects(rect(locate("openDetails"))));
        QVERIFY(!rect(stop).intersects(rect(locate("moreChat"))));
        QVERIFY(locate("progress") && header.contains(rect(locate("progress"))));
        QCOMPARE(rect(stream),area);
        QCOMPARE(rect(bubble("msg9")),last);
        QCOMPARE(stop->property("symbol").toString(),QStringLiteral("stop"));
        QVERIFY(stop->property("text").toString().contains("取消传输"));
        const auto position=rect(stop);
        find("feedback")->setProperty("text","");
        QTRY_VERIFY(locate("fileCaption"));
        QCOMPARE(rect(stop),position);
        p.roomSelected=false;
        p.peer.clear();
        p.refresh();
        QTRY_VERIFY(!locate("chatHeader") && locate("progress") && locate("fileCaption"));
        shot("download-away");
        auto band=rect(locate("transfer"));
        QVERIFY(!band.isEmpty() && view->contentItem()->boundingRect().contains(band));
        QVERIFY(band.bottom()<=view->height()-12);
        QVERIFY(band.contains(rect(stop)) && band.contains(rect(locate("progress"))));
        QVERIFY(!rect(stop).intersects(rect(locate("fileCaption"))));
        p.fileBusy=false;
        p.fraction=0;
        p.fileStatus.clear();
        emit p.changed();
        QTRY_VERIFY(!locate("stopTransfer"));
        engine.rootContext()->setContextProperty("reducedMotion",false);
        view->setProperty("night",false);
        size(1280,720);
    }

    void elsewhere() {
        configured();
        seed();
        auto &p=*panel;
        view->setProperty("page","chat");
        view->setProperty("night",false);
        size(1024,680);
        conversation(true,true);
        p.fraction=1;
        p.startFile(QStringLiteral("正在准备附件"));
        QCOMPARE(p.fraction,-1.0);
        QVERIFY(!p.fileElsewhere());
        p.fraction=0.63;
        p.fileStatus="上传 63%";
        emit p.changed();
        QTRY_VERIFY(locate("progress") && locate("fileCaption"));
        auto caption=[&] { return find("fileCaption")->property("text").toString(); };
        QCOMPARE(caption(),QStringLiteral("上传 63%"));
        shot("sending-group");
        record("03-group",560);
        QVERIFY(!locate("fileContext"));
        conversation(false);
        record("04-elsewhere",430);
        shot("sending-away");
        auto check=[&](const QString &value) {
            QVERIFY(p.fileElsewhere());
            auto *label=locate("fileContext");
            auto *stop=locate("stopTransfer");
            auto *header=locate("chatHeader");
            auto *amount=locate("fileCaption");
            auto *title=locate("openDetails");
            QVERIFY(label && stop && header && amount && title);
            QCOMPARE(label->property("text").toString(),QStringLiteral("其他聊天"));
            QCOMPARE(caption(),value);
            QCOMPARE(stop->property("text").toString(),QStringLiteral("取消其他聊天的传输"));
            const auto rect=[](const QQuickItem *part) {
                return part->mapRectToScene(part->boundingRect());
            };
            QVERIFY(!rect(label).intersects(rect(amount)));
            for (const auto *part:{label,amount}) {
                QVERIFY(rect(header).contains(rect(part)));
                QVERIFY(!rect(part).intersects(rect(stop)) && !rect(part).intersects(rect(title)));
                QVERIFY(part->property("contentWidth").toReal()<=part->width()+1);
                QVERIFY(!part->property("truncated").toBool());
            }
        };
        check(QStringLiteral("上传 63%"));
        p.fileBusy=false;
        p.fileRetry=true;
        p.fileStatus="传输中断，恢复连接后可以重试。";
        emit p.changed();
        record("04a-retry",640);
        shot("retry-away");
        QVERIFY(p.fileElsewhere());
        QCOMPARE(caption(),QStringLiteral("其他聊天 · 传输中断，恢复连接后可以重试。"));
        QVERIFY(!locate("fileContext"));
        conversation(true,true);
        record("04b-back",570);
        shot("retry-group");
        QCOMPARE(caption(),p.fileStatus);
        QVERIFY(!p.fileElsewhere());
        p.fileRetry=false;
        p.dismissFile();
        QVERIFY(p.origin.isEmpty());
        size(700,520);
        view->setProperty("night",true);
        conversation(false);
        p.startFile(QStringLiteral("正在准备下载"));
        QCOMPARE(p.fraction,-1.0);
        p.fraction=0.97;
        p.fileStatus="下载 97%";
        emit p.changed();
        shot("saving-private");
        QVERIFY(!p.fileElsewhere() && !locate("fileContext"));
        conversation(true,true);
        record("05-elsewhere",430);
        shot("saving-away");
        check(QStringLiteral("下载 97%"));
        p.fileStatus="正在检查文件…";
        p.fraction=-1;
        emit p.changed();
        engine.rootContext()->setContextProperty("reducedMotion",true);
        shot("checking-away");
        check(QStringLiteral("正在检查文件…"));
        emit p.banner("周言 · 明天见！");
        QTRY_VERIFY(locate("feedback"));
        shot("checking-notice");
        QVERIFY(locate("progress") && locate("stopTransfer") && !locate("fileContext"));
        auto *stop=locate("stopTransfer");
        const auto hint=QStringLiteral("取消其他聊天的传输 · 正在检查文件…");
        QCOMPARE(stop->property("text").toString(),hint);
        QTest::mouseMove(view,stop->mapToScene(stop->boundingRect().center()).toPoint());
        QTRY_VERIFY(stop->property("hovered").toBool());
        record("06-check",820);
        if (!folder.isEmpty() && qEnvironmentVariableIsSet("CIPHERCHAT_FILM")) shot("checking-hint");
        QTest::mouseMove(view,{1,1});
        find("feedback")->setProperty("text","");
        engine.rootContext()->setContextProperty("reducedMotion",false);
        p.fileBusy=false;
        p.fraction=0;
        p.dismissFile();
        QVERIFY(!p.fileElsewhere());
        QTRY_VERIFY(!locate("stopTransfer"));
        view->setProperty("night",false);
        size(1280,720);
    }

    void attachments() {
        configured();
        seed();
        auto &p=*panel;
        view->setProperty("page","chat");
        view->setProperty("night",false);
        size(1024,680);
        conversation(false);
        p.history.clear();
        auto file=[&](QString author,QString name,QString time,QString mime,int bytes) {
            auto row=note(author,name,time,p.history.size());
            row["file"]=row["fileEnvelope"]=true;
            row["media"]=mime;
            row["bytes"]=bytes;
            p.history.append(row);
            return row.value("id").toString();
        };
        const auto photo=file(lin,"日落.png","15:43","image/png",7289);
        const auto key=lin+"/"+photo;
        p.authenticatedFiles.insert(key);
        auto picture=[&](QRect clip) {
            QByteArray png;
            QBuffer data(&png);
            QVERIFY(data.open(QIODevice::WriteOnly));
            const auto image=landscape().copy(clip).scaled(248,156,Qt::KeepAspectRatio,Qt::SmoothTransformation);
            QVERIFY(image.save(&data,"PNG"));
            QVERIFY(p.filePreviews.insert(key,png));
            p.refresh();
        };
        const auto one=file(me,"北门集合.pdf","15:44","application/pdf",621700);
        const auto two=file(me,"路线图.pdf","15:44","application/pdf",128000);
        const auto last=file(lin,"周末徒步计划.txt","15:45","text/plain",1637);
        p.authenticatedFiles.insert(lin+"/"+last);
        p.statistics[lin]=QVariantMap{{"last",p.history.last().value("stamp")},{"author",lin},{"preview","[文件] 周末徒步计划.txt"}};
        picture({0,67,496,178});
        QTRY_VERIFY(fits() && bubble(photo) && bubble(one) && bubble(last));
        shot("wide-photo");
        qInfo()<<"file height"<<bubble(one)->height()<<bubble(last)->height()<<bubble(photo)->height();
        auto compact=[&] {
            for (auto *row:bubbles()) {
                const auto *label=row->findChild<QQuickItem *>("fileMeta");
                if (!label || label->property("lineCount").toInt()!=1) return false;
            }
            return true;
        };
        const bool single=compact();
        const auto high=bubble(one)->height();
        const auto wide=bubble(photo)->width();
        picture({235,0,156,312});
        QTRY_VERIFY(bubble(photo) && fits());
        shot("tall-photo");
        const auto slim=bubble(photo)->width();
        const bool tall=compact();
        view->setProperty("night",true);
        size(800,600);
        QTRY_VERIFY(bubble(last) && fits());
        shot("compact-files");
        size(700,520);
        p.history[1]["body"]="周末山行计划 - 北门集合时间与紧急联系人 - ScenicRoute202612240001.pdf";
        p.history[2]["body"]="NorthGateToWestLakeWalkingDirectionsAndMeetingPoints-2026.pdf";
        p.history[3]["bytes"]=12345678;
        p.refresh();
        QTRY_VERIFY(fits() && bubble(one) && bubble(two) && bubble(last));
        shot("long-files");
        QVERIFY(high<=60);
        QVERIFY(slim<wide);
        QVERIFY(single && tall && compact());
        for (int i:{1,2}) {
            auto *name=bubble(i==1 ? one : two)->findChild<QQuickItem *>("messageBody");
            QVERIFY(name);
            const auto text=p.history[i].value("body").toString();
            QCOMPARE(name->property("text").toString(),text);
            QRectF dot,end;
            QVERIFY(QMetaObject::invokeMethod(name,"positionToRectangle",Q_RETURN_ARG(QRectF,dot),Q_ARG(int,int(text.size()-4))));
            QVERIFY(QMetaObject::invokeMethod(name,"positionToRectangle",Q_RETURN_ARG(QRectF,end),Q_ARG(int,int(text.size()-1))));
            QCOMPARE(dot.y(),end.y());
        }
        view->setProperty("night",false);
        size(1280,720);
    }

    void previews() {
        Previews photos;
        const auto data=picture();
        for (int i=0;i<24;++i) {
            const auto key="room/"+QString::number(i);
            QVERIFY(photos.insert(key,data));
            QVERIFY(photos.value(key).source.startsWith("image://saved/"));
        }
        const auto first=photos.value("room/0");
        QVERIFY(!photos.insert("room/0","broken"));
        QVERIFY(!photos.insert("room/0",QByteArray(128*1024+1,'0')));
        QCOMPARE(photos.value("room/0").source,first.source);
        QByteArray extra;
        QBuffer buffer(&extra);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(landscape().save(&buffer,"PNG"));
        QVERIFY(!photos.insert("room/0",extra));
        QVERIFY(photos.insert("other/0",data));
        QVERIFY(photos.value("room/0").source.isEmpty());
        const auto current=photos.value("other/0").source;
        QVERIFY(photos.insert("other/0",data));
        QVERIFY(!photos.value("room/1").source.isEmpty());
        QVERIFY(photos.value("other/0").source!=current);
        photos.clear("room/");
        QVERIFY(photos.value("room/1").data.isEmpty());
        QVERIFY(!photos.value("other/0").source.isEmpty());
        photos.clear();
        QVERIFY(photos.value("other/0").source.isEmpty());
    }

    void alignment() {
        seed();
        auto &p=*panel;
        size(1024,768);
        view->setProperty("page","chat");
        view->setProperty("night",false);
        conversation(true,true);
        const auto all=p.groupRows;
        const auto key=room+"/msg8";
        const auto preview=picture();
        auto gap=[&]() {
            if (p.groupRows.isEmpty()) return -1.0;
            auto *entry=bubble(p.groupRows.last().value("id").toString());
            if (!entry) return -2.0;
            return stream->height()-entry->mapRectToItem(stream,entry->boundingRect()).bottom();
        };
        int displaced=0;
        auto check=[&](const QString &name) {
            const auto first=view->grabWindow();
            QVERIFY(!first.isNull());
            if (!folder.isEmpty() && !name.isEmpty()) QVERIFY(first.save(folder+"/"+name+"-first.png"));
            if (name=="expanded") {
                auto *photo=locate("openImage");
                QVERIFY(photo);
                auto *image=photo->property("contentItem").value<QQuickItem *>();
                QVERIFY(image);
                const auto center=image->mapToScene(image->boundingRect().center())*view->devicePixelRatio();
                const auto color=first.pixelColor(center.toPoint());
                qInfo()<<"preview first"<<image->property("status")<<color;
                QCOMPARE(image->property("status").toInt(),1);
                QVERIFY(color.red()<232);
            }
            if (qAbs(gap())>1.0) {
                qInfo()<<"bottom gap"<<name<<gap()<<stream->property("topMargin")<<stream->property("contentHeight");
                ++displaced;
            }
            QTRY_VERIFY(qAbs(gap())<=1.0 && stream->property("atYEnd").toBool());
            QVERIFY(fits());
            if (!name.isEmpty()) shot(name);
        };
        p.groupRows.clear();
        p.refresh();
        QVERIFY(!view->grabWindow().isNull());
        p.groupRows={all[0]};
        recap();
        p.refresh();
        check("single");
        if (QTest::currentTestFailed()) return;
        p.authenticatedFiles.remove(key);
        p.filePreviews.remove(key);
        p.groupRows.append(all[8]);
        recap();
        p.refresh(true);
        QTRY_VERIFY(bubble("msg8") && stream->property("atYEnd").toBool() && qAbs(gap())<=1.0 &&
                    bubble("msg8")->parentItem()->opacity()>=1.0);
        shot("incoming");
        p.authenticatedFiles.insert(key);
        QVERIFY(p.filePreviews.insert(key,preview));
        p.refresh();
        check("expanded");
        if (QTest::currentTestFailed()) return;
        for (int i=0;i<8;++i) {
            p.groupRows=i%2 ? all.mid(0,2) : all;
            recap();
            p.refresh();
            size(i%2 ? 740 : 1024,i%2 ? 744 : 600);
            check(i==0 ? "grow" : i==1 ? "shrink" : "");
            if (QTest::currentTestFailed()) return;
        }
        QCOMPARE(displaced,0);
    }

    void cycles() {
        seed();
        auto &p=*panel;
        size(800,600);
        view->setProperty("page","chat");
        view->setProperty("night",false);
        conversation(true);
        qInfo()<<"buffer"<<stream->property("cacheBuffer").toInt();
        QVERIFY(!view->grabWindow().isNull());
        QList<QVariantMap> rows;
        for (int i=0;i<96;++i) {
            auto sender=i%4<2 ? lin : me;
            auto message=note(sender,i%3 ? "还记得那段沿湖的步道吗？" : "我们在车站等你，慢慢来。","10:35",i);
            message["account"]=lin;
            rows.append(message);
        }
        int stale=0,early=0;
        for (int i=0;i<16;++i) {
            p.roomSelected=false;
            p.peer=lin;
            p.history=rows;
            p.groupRows.clear();
            recap();
            p.refresh();
            stream->setProperty("follow",false);
            QVERIFY(QMetaObject::invokeMethod(stream,"positionViewAtIndex",Q_ARG(int,18+i),Q_ARG(int,0)));
            QVERIFY(!view->grabWindow().isNull());
            QCOMPARE(p.messages()->rowCount(),rows.size());
            if (i==0) shot("long-list");
            conversation(true);
            const auto frame=view->grabWindow();
            QVERIFY(!frame.isNull());
            QCOMPARE(p.messages()->rowCount(),8);
            if (!bubble("msg7") || !stream->property("atYEnd").toBool() || locate("downToLatest")) {
                if (early==0 && !folder.isEmpty()) QVERIFY(frame.save(folder+"/not-at-end.png"));
                ++early;
            }
            for (auto *part:bubbles()) {
                if (part->property("note").toMap().value("account").toString()==room) continue;
                if (stale==0) {
                    if (!folder.isEmpty()) QVERIFY(frame.save(folder+"/stale.png"));
                    const auto *row=part->parentItem();
                    qInfo()<<"old row"<<i<<row->property("index")<<row->isEnabled()<<row->opacity()
                           <<part->mapRectToItem(stream,part->boundingRect());
                }
                ++stale;
            }
            if (i==0) {
                if (!folder.isEmpty()) QVERIFY(frame.save(folder+"/switch-first.png"));
                record("03-switch",370);
                shot("short-list");
            }
            QTRY_VERIFY(stream->property("atYEnd").toBool() && bubble("msg7"));
        }
        qInfo()<<"shortened"<<16<<"stale"<<stale<<"early"<<early;
        QCOMPARE(stale,0);
        QCOMPARE(early,0);
        p.names[lin]="沿着湖边走走停停的摄影爱好者";
        auto group=p.groupStats.value(room).toMap();
        group["preview"]="北门见，不要走错啦";
        p.groupStats[room]=group;
        auto own=p.groupStats.value("film").toMap();
        own["author"]=me;
        own["message"]="sample";
        own["progress"]=2;
        p.groupStats["film"]=own;
        conversation(false);
        QTRY_VERIFY(fits());
        QTest::mouseMove(view,QPoint(2,2));
        const auto *inbox=find("chats");
        QVERIFY(inbox);
        auto *content=inbox->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        const auto pinned=[&]() -> QQuickItem * {
            for (auto *tile:content->childItems())
                if (tile->objectName()=="conversationRow" && tile->isVisible() &&
                    tile->property("entry").toMap().value("room")==room) return tile;
            return nullptr;
        };
        const auto check=[&] {
            auto *tile=pinned();
            const auto *name=tile ? locate("previewName",tile) : nullptr;
            const auto *body=tile ? locate("previewText",tile) : nullptr;
            return tile && name && body &&
                name->property("truncated").toBool() && body->property("text").toString().startsWith("：北门见") &&
                body->width()>=66 && name->width()<=body->width() &&
                name->mapToScene({name->width(),0}).x()<=body->mapToScene({0,0}).x()+1;
        };
        shot("summary");
        QTRY_VERIFY(check());
        view->setProperty("night",true);
        size(700,520);
        shot("summary-small");
        QTRY_VERIFY(check());
        size(800,600);
        view->setProperty("night",false);
        p.names[lin]="Leo Chen";
        p.refresh();
        QTRY_VERIFY(pinned() && locate("previewName",pinned()) &&
                    locate("previewName",pinned())->property("text")=="Leo Chen" &&
                    !locate("previewName",pinned())->property("truncated").toBool());
        seed();
        p.refresh();
    }

    void contrast() {
        auto *theme=find("chatColors");
        QVERIFY(theme);
        auto luminance=[](QColor color) {
            auto linear=[](double value) {
                return value<=0.04045 ? value/12.92 : std::pow((value+0.055)/1.055,2.4);
            };
            return linear(color.redF())*0.2126+linear(color.greenF())*0.7152+linear(color.blueF())*0.0722;
        };
        auto ratio=[&](QColor foreground,QColor background) {
            const auto a=luminance(foreground)+0.05,b=luminance(background)+0.05;
            return qMax(a,b)/qMin(a,b);
        };
        auto color=[&](const char *name) { return theme->property(name).value<QColor>(); };
        const auto initial=view->property("night");
        const auto reset=qScopeGuard([&]{view->setProperty("night",initial);});
        for (const bool dark:{false,true}) {
            view->setProperty("night",dark);
            QTRY_VERIFY(!theme->property("switching").toBool());
            QCOMPARE(theme->property("dark").toBool(),dark);
            double least=21;
            for (auto background:{"panel","canvas","sunken","paper","sent","received","wash","pressed","over"}) {
                const auto base=color(background);
                QVERIFY2(base.isValid(),background);
                for (auto name:{"ink","muted","accent","danger","warning","read","icon"}) {
                    const auto foreground=color(name);
                    QVERIFY2(foreground.isValid(),name);
                    const auto result=ratio(foreground,base);
                    least=qMin(least,result);
                    const auto pair=QString("%1 / %2 = %3").arg(name,background).arg(result);
                    QVERIFY2(result>=4.5,qPrintable(pair));
                }
            }
            auto palette=[&](const char *name){
                const auto shades=theme->property(name);
                if (shades.canConvert<QJSValue>()) return shades.value<QJSValue>().toVariant().toList();
                return shades.toList();
            };
            const auto tones=palette("tones"),names=palette("names");
            QCOMPARE(tones.size(),10);
            QCOMPARE(names.size(),tones.size());
            double badges=21;
            for (int i=0;i<tones.size();++i) {
                const auto top=QColor(tones[i].toString()).lighter(qRound(100*theme->property("sheen").toReal()));
                badges=qMin(badges,ratio(Qt::white,top));
                QVERIFY(ratio(QColor(names[i].toString()),color("received"))>=4.5);
            }
            QVERIFY(badges>=4.5);
            QVERIFY(ratio(color("solidText"),color("solid"))>=4.5);
            QVERIFY(ratio(color("muted"),color("wash"))>=4.5);
            qInfo()<<"inactive contrast"<<dark<<ratio(color("muted"),color("wash"));
            QVERIFY(ratio(color("railInk"),color("rail"))>=4.5);
            QImage tint(1,1,QImage::Format_RGB32);
            tint.fill(color("sent"));
            auto accent=color("accent");
            accent.setAlphaF(theme->property("tint").toReal());
            QPainter painter(&tint);
            painter.fillRect(tint.rect(),accent);
            painter.end();
            const auto quote=ratio(color("quote"),tint.pixelColor(0,0));
            QVERIFY(quote>=4.5);
            qInfo()<<"night"<<dark<<"min"<<least<<"time"<<ratio(color("muted"),color("sent"))
                   <<"quote"<<quote<<"badge"<<badges;
        }
    }

    void matrix_data() {
        QTest::addColumn<QSize>("area");
        for (const auto &area:{QSize(800,600),QSize(1024,768),QSize(1280,720),QSize(1440,900),QSize(1920,1080)})
            QTest::addRow("%dx%d",area.width(),area.height())<<area;
    }
    void matrix() {
        QFETCH(QSize,area);
        seed();
        const auto minimum=view->minimumSize(),maximum=view->maximumSize();
        const auto reset=qScopeGuard([&]{view->setMaximumSize(maximum); view->setMinimumSize(minimum);});
        const auto desktop=view->screen()->availableGeometry().size();
        if (area.width()>desktop.width() || area.height()>desktop.height()) {
            // 仅测试窗口允许客户区超出本机桌面。
            qInfo()<<"oversize"<<area<<"screen"<<view->screen()->size();
            view->setMinimumSize(area);
            view->setMaximumSize(area);
        }
        size(area.width(),area.height());
        QCOMPARE(view->size(),area);
        const auto tag=QString("%1x%2-").arg(area.width()).arg(area.height());
        const int scale=qRound(100*view->devicePixelRatio());
        if (qEnvironmentVariableIsSet("CIPHERCHAT_SCALE")) QCOMPARE(scale,qEnvironmentVariableIntValue("CIPHERCHAT_SCALE"));
        view->setProperty("page","chat");
        view->setProperty("wallpaper",1);
        QTest::mouseMove(view,QPoint(1,1));
        auto rect=[&](const QString &name){
            auto *item=locate(name);
            if (!item) return QRectF{};
            return item->mapRectToScene(item->boundingRect());
        };
        auto valid=[&]{
            if (!fits()) return false;
            const auto client=view->contentItem()->boundingRect().adjusted(-1,-1,1,1);
            for (auto name:{"conversationRow","openDetails","moreChat","composer","inputBar","sendMessage"}) {
                const auto box=rect(name);
                if (box.isEmpty() || !client.contains(box)) return false;
            }
            const auto chat=stream->mapRectToScene(stream->boundingRect());
            return !chat.intersects(rect("openDetails")) && !chat.intersects(rect("inputBar")) &&
                   !rect("composer").intersects(rect("sendMessage")) &&
                   rect("conversationRow").right()<chat.left() &&
                   !rect("moreChat").intersects(rect("openDetails"));
        };
        for (const bool dark:{false,true}) {
            const auto title=tag+(dark ? "dark" : "light");
            QTest::mouseMove(view,QPoint(1,1));
            view->setProperty("night",dark);
            conversation(true);
            QTRY_VERIFY(valid() && bubble("msg7"));
            const auto close=[&](const QString &id){
                const auto *last=bubble(id);
                if (!last) return false;
                const auto box=last->mapRectToItem(stream,last->boundingRect());
                return qAbs(stream->height()-box.bottom())<=1;
            };
            QTRY_VERIFY(close("msg7"));
            shot(title);
            conversation(false,true);
            QTRY_VERIFY(valid() && bubble("msg9"));
            QTRY_VERIFY(close("msg9"));
            shot(title+"-direct");
            if (area.width()==800) {
                auto *file=bubble("msg9");
                QVERIFY(file);
                auto *menu=file->findChild<QObject *>("messageMenu");
                context(file->mapToScene(QPointF(file->width()-6,file->height()-8)).toPoint());
                QTRY_VERIFY(contained(menu));
                shot(title+"-menu");
                escape(menu);
                click(locate("openDetails"));
                QTRY_VERIFY(contained(find("contactDetails")));
                shot(title+"-info");
                escape(find("contactDetails"));
            }
        }
    }

    void profile() {
        // 上一次场景可能已经放入图片和聊天记录。
        qInfo()<<"resident-entry-KiB"<<resident();
        seed();
        auto &p=*panel;
        size(1280,720);
        view->setProperty("page","chat");
        view->setProperty("night",false);
        conversation(false);
        const auto intake=QDateTime(QDate::currentDate(),QTime(9,0));
        p.history.clear();
        for (int i=0;i<512;++i) {
            const auto stamp=intake.addSecs(i*48);
            const auto body=i%9==0 ? "靠窗那排视野很好，能看到湖边。\n到站后先去寄存行李吧。" :
                i%5==0 ? "Seven little steps before sunset." :
                i%7==0 ? "好" : "我已经把新的路线发到群里了。";
            auto row=note((i/2)%2 ? me : lin,body,stamp.toString("MM-dd HH:mm"),i);
            row["stamp"]=stamp.toMSecsSinceEpoch();
            if (i%13==1) row["reply"]="msg"+QString::number(i-1);
            p.history.append(row);
        }
        // 合成联系人只增加渲染负载，不发起网络连接。
        for (int i=0;i<72;++i) {
            const auto id=QString("demo%1").arg(i);
            p.names[id]=QString("测试好友 %1").arg(i);
            p.details[id]={{"name",p.names[id]},{"account",id},{"username",id}};
            p.statistics[id]=QVariantMap{{"last",intake.addSecs(-60*i).toMSecsSinceEpoch()},
                {"message","sample"+id},{"progress",1},{"author",me},{"preview","周末见"}};
        }
        recap();
        p.refresh();
        QTRY_COMPARE(stream->property("count").toInt(),512);
        QTRY_VERIFY(stream->property("atYEnd").toBool() && fits());
        shot("history");
        auto report=[](QString label,QList<double> values) {
            if (values.isEmpty()) return;
            std::sort(values.begin(),values.end());
            const auto p95=(values.size()*95+99)/100-1;
            qInfo().noquote()<<label<<"n"<<values.size()<<"p50"<<values[values.size()/2]<<"p95"<<values[p95]
                <<"max"<<values.last()<<"over33"<<std::count_if(values.begin(),values.end(),[](double n){return n>33.34;});
        };
        qInfo()<<"resident-start-KiB"<<resident();
        std::array<QList<double>,2> samples;
        QSignalSpy added(p.messages(),&QAbstractItemModel::rowsInserted);
        QSignalSpy reset(p.messages(),&QAbstractItemModel::modelReset);
        for (int i=0;i<66;++i) {
            auto &last=p.history.last();
            last["mark"]=i%2 ? "read" : "double";
            QElapsedTimer clock;
            clock.start();
            p.refresh(true);
            if (i>=6) samples[0].append(clock.nsecsElapsed()/1e6);
            clock.restart();
            p.filter(i%2 ? "" : "林小满");
            if (i>=6) samples[1].append(clock.nsecsElapsed()/1e6);
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        }
        report("receipt-ms",samples[0]);
        report("filter-ms",samples[1]);
        p.filter("DEMO68");
        QCOMPARE(p.inbox.rowCount(),1);
        QCOMPARE(p.inbox.data(p.inbox.index(0),Qt::UserRole).toMap().value("account"),"demo68");
        p.filter("");
        QCOMPARE(p.inbox.rowCount(),83);
        QCOMPARE(added.size(),0);
        QCOMPARE(reset.size(),0);
        const auto before=resident();
        stream->setProperty("follow",false);
        const auto start=stream->property("contentY").toReal();
        QVERIFY(start-stream->property("originY").toReal()>11000);
        QPropertyAnimation scroll(stream,"contentY");
        scroll.setDuration(2400);
        scroll.setStartValue(start);
        scroll.setEndValue(start-9800);
        struct Trace {
            QMutex mutex;
            QList<qint64> stamps;
            QElapsedTimer clock;
        };
        auto trace=std::make_shared<Trace>();
        trace->clock.start();
        const auto connection=connect(view,&QQuickWindow::frameSwapped,view,[trace]{
            QMutexLocker lock(&trace->mutex);
            trace->stamps.append(trace->clock.nsecsElapsed());
        },Qt::DirectConnection);
        scroll.start();
        const auto stopped=QTest::qWaitFor([&]{return scroll.state()==QAbstractAnimation::Stopped;},5000);
        disconnect(connection);
        QVERIFY(stopped);
        QList<double> intervals;
        {
            QMutexLocker lock(&trace->mutex);
            for (int i=1;i<trace->stamps.size();++i)
                intervals.append((trace->stamps[i]-trace->stamps[i-1])/1e6);
        }
        QVERIFY(!intervals.isEmpty());
        report("swap-ms",intervals);
        QTRY_VERIFY(fits());
        shot("scroll");
        qInfo()<<"resident-KiB"<<before<<resident()<<"visible"<<bubbles().size()<<"delegates"<<stream->property("contentItem").value<QQuickItem *>()->childItems().size();
        auto *down=locate("downToLatest");
        QTRY_VERIFY(down && down->isEnabled() && down->opacity()>0.95);
        click(down);
        QTRY_VERIFY(stream->property("atYEnd").toBool() && fits());
        QCOMPARE(added.size(),0);
        QCOMPARE(reset.size(),0);
        shot("latest");
        const auto stamp=intake.addDays(2).toMSecsSinceEpoch();
        for (const auto &id:{"demo68","demo69"}) {
            auto entry=p.statistics.value(id).toMap();
            entry["last"]=stamp;
            entry["pinned"]=true;
            p.statistics[id]=entry;
        }
        p.names["demo68"]="Zed";
        p.names["demo69"]="Ann";
        p.refresh();
        auto account=[](Rows &model,int i) {
            return model.data(model.index(i),Qt::UserRole).toMap().value("account").toString();
        };
        QCOMPARE(account(p.inbox,0),"demo68");
        QCOMPARE(account(p.inbox,1),"demo69");
        QCOMPARE(account(p.roster,0),"demo69");
        QCOMPARE(account(p.roster,1),"demo68");
        auto entry=p.statistics.value("demo68").toMap();
        entry["last"]=stamp+1000;
        entry["pinned"]=false;
        p.statistics["demo68"]=entry;
        p.refresh();
        QCOMPARE(account(p.inbox,0),"demo69");
        QCOMPARE(account(p.roster,0),"demo69");
        QCOMPARE(account(p.roster,1),"demo68");
    }

    void catalogue() {
        configured();
        auto &p=*panel;
        size(800,600);
        view->setProperty("night",false);
        view->setProperty("page","login");
        p.state="offline";
        p.notice="invalid_credentials";
        emit p.changed();
        shot("error");
        QVERIFY(!find("join")->property("enabled").toBool());
        click(locate("toggleAccount"));
        QTRY_VERIFY(view->property("signup").toBool());
        shot("register-away");
        QVERIFY(p.problem().isEmpty());
        p.notice="certificate_rejected";
        emit p.changed();
        click(locate("toggleAccount"));
        QTRY_VERIFY(!view->property("signup").toBool());
        QVERIFY(p.problem().contains("证书验证失败"));
        p.notice.clear();
        emit p.changed();
        auto *method=locate("recoverDevice");
        QVERIFY(method);
        click(method);
        QTRY_VERIFY(view->property("recovering").toBool() && locate("recoveryCode"));
        QVERIFY(!find("join")->property("enabled").toBool());
        shot("recover");
        const auto token=QUuid::createUuid().toString(QUuid::Id128);
        find("username")->setProperty("text","summer");
        find("password")->setProperty("text",QUuid::createUuid().toString());
        find("recoveryCode")->setProperty("text",token.left(31));
        QVERIFY(!find("join")->property("enabled").toBool());
        find("recoveryCode")->setProperty("text",token);
        QTRY_VERIFY(find("join")->property("enabled").toBool());
        click(locate("join"));
        record("00-recover",460);
        QTRY_VERIFY(contained(find("changeDevice")));
        QCOMPARE(p.state,QString("offline"));
        shot("recover-confirm");
        escape(find("changeDevice"));
        click(locate("cancelRecovery"));
        QTRY_VERIFY(!view->property("recovering").toBool());
        QVERIFY(find("password")->property("text").toString().isEmpty());
        QVERIFY(find("recoveryCode")->property("text").toString().isEmpty());
        QCOMPARE(p.state,QString("offline"));
        view->setProperty("night",true);
        shot("login-dark");
        view->setProperty("signup",true);
        shot("register-dark");
        view->setProperty("signup",false);
        QVERIFY(QMetaObject::invokeMethod(view,"advanced"));
        find("address")->setProperty("text","");
        find("path")->setProperty("text","");
        find("custom")->setProperty("checked",true);
        QTRY_VERIFY(contained(find("connection")));
        QVERIFY(!locate("builtin") && !locate("custom") && locate("path"));
        QVERIFY(!find("apply")->property("enabled").toBool());
        shot("connection");
        auto *host=find("address");
        auto *port=find("port");
        auto *apply=find("apply");
        auto *setup=find("connectionPreferences");
        QVERIFY(host && port && apply && setup);
        const auto saved=setup->property("address");
        port->setProperty("text","0");
        QTRY_VERIFY(locate("addressIssue") && !apply->property("enabled").toBool());
        shot("port-error");
        port->setProperty("text","8443");
        auto *ca=find("path");
        QVERIFY(ca);
        ca->setProperty("text","public.pem");
        for (const auto &invalid:{"localhost:0","localhost:65536","localhost:","[::1]:999999","localhost:no",
                                 "https://localhost","user@localhost","local host","localhost/ignored","[localhost]:8443"}) {
            host->setProperty("text",invalid);
            QVERIFY2(!apply->property("enabled").toBool(),invalid);
            QVERIFY(locate("addressIssue"));
        }
        for (const auto &test:{"localhost","localhost:8443","[::1]:8443","::1","[::1]"}) {
            host->setProperty("text",test);
            QVERIFY2(apply->property("enabled").toBool(),test);
            QVERIFY(!locate("addressIssue"));
        }
        auto enterAddress=[&](const QString &value) {
            QTest::keyClick(view,Qt::Key_A,Qt::ControlModifier);
            QInputMethodEvent edit;
            edit.setCommitString(value);
            QCoreApplication::sendEvent(host,&edit);
            QCOMPARE(host->property("text").toString(),value);
        };
        enterAddress("localhost:1200");
        QCOMPARE(port->property("text").toString(),QStringLiteral("1200"));
        enterAddress("localhost");
        QCOMPARE(port->property("text").toString(),QStringLiteral("8443"));
        enterAddress("[::1]:2024");
        QCOMPARE(port->property("text").toString(),QStringLiteral("2024"));
        QTest::keyClick(view,Qt::Key_Return);
        QTRY_COMPARE(host->property("text").toString(),QStringLiteral("::1"));
        QCOMPARE(port->property("text").toString(),QStringLiteral("2024"));
        QVERIFY(locate("path")->hasActiveFocus());
        ca->setProperty("text","");
        QVERIFY(!apply->property("enabled").toBool());
        escape(find("connection"));
        QCOMPARE(setup->property("address"),saved);
        QTRY_VERIFY(find("password")->property("activeFocus").toBool());
        view->setProperty("night",false);
        seed();
        p.roomSelected=false;
        p.peer.clear();
        p.refresh();
        view->setProperty("page","chat");
        shot("empty");
        QVERIFY(!locate("chatHeader"));
        find("filter")->setProperty("text","海边");
        p.filter("海边");
        QTRY_COMPARE(p.conversations()->rowCount(),0);
        shot("no-results");
        find("filter")->setProperty("text","");
        p.filter({});
        QTest::keyClick(view,Qt::Key_K,Qt::ControlModifier);
        QTRY_VERIFY(locate("filter")->hasActiveFocus());
        QInputMethodEvent commit;
        commit.setCommitString("周");
        QCoreApplication::sendEvent(locate("filter"),&commit);
        QTRY_COMPARE(p.conversations()->rowCount(),2);
        QCOMPARE(find("chats")->property("currentIndex").toInt(),0);
        QCOMPARE(p.filtered("周",0).value("room").toString(),room);
        QVERIFY(p.filtered("另一个词",0).isEmpty() && p.filtered("周",2).isEmpty());
        QTest::keyClick(view,Qt::Key_Down);
        QCOMPARE(find("chats")->property("currentIndex").toInt(),1);
        QCOMPARE(p.filtered("周",1).value("account").toString(),yan);
        shot("filter-keys");
        auto *selected=find("chats")->property("currentItem").value<QQuickItem *>();
        QVERIFY(selected && selected->property("entry").toMap().value("account")==yan);
        auto *matched=selected->findChild<QObject *>("conversationMenu");
        QVERIFY(matched);
        QTest::keyClick(view,Qt::Key_F10,Qt::ShiftModifier);
        record("00d-keymenu",420);
        QTRY_VERIFY(contained(matched));
        QVERIFY(selected->property("candidate").toBool());
        shot("filter-menu");
        escape(matched);
        QTRY_VERIFY(locate("filter")->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Up);
        QCOMPARE(find("chats")->property("currentIndex").toInt(),0);
        QTest::keyClick(view,Qt::Key_Escape);
        QVERIFY(find("filter")->property("text").toString().isEmpty());
        QTRY_VERIFY(p.conversations()->rowCount()>2);
        conversation(false);
        p.trust="new";
        p.encrypted=false;
        emit p.changed();
        shot("first-contact");
        p.trust="changed";
        emit p.changed();
        shot("identity");
        open("rotation");
        shot("accept-device");
        escape(find("rotation"));
        p.trust="verified";
        p.encrypted=true;
        p.online.remove(lin);
        p.refresh();
        shot("offline");
        p.online.insert(lin);
        p.completed=true;
        p.term="路线";
        p.matches={p.history.at(1)};
        p.refresh();
        QTest::keyClick(view,Qt::Key_F,Qt::ControlModifier);
        record("00a-search",370);
        QTRY_VERIFY(contained(find("historyDialog")));
        QTRY_VERIFY(locate("historyQuery") && locate("historyQuery")->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_K,Qt::ControlModifier);
        QVERIFY(locate("historyQuery")->hasActiveFocus());
        QTRY_VERIFY(locate("resultSender") && locate("resultText"));
        QCOMPARE(locate("resultSender")->property("text").toString(),"林小满");
        QCOMPARE(locate("resultText")->property("text").toString(),"我找到一条沿湖的路线。");
        shot("search");
        find("historyQuery")->setProperty("text","北门");
        QTRY_COMPARE(find("searchResults")->property("count").toInt(),0);
        shot("retype");
        p.term="北门";
        p.matches={p.history.at(4),p.history.at(3)};
        emit p.changed();
        QTRY_COMPARE(find("searchResults")->property("count").toInt(),2);
        QTRY_VERIFY(locate("resultText"));
        shot("search-two");
        p.matches.clear();
        p.term="未找到";
        find("historyQuery")->setProperty("text",p.term);
        emit p.changed();
        shot("empty-search");
        escape(find("historyDialog"));
        p.resetMatches();
        open("contactDetails","01-profile");
        click(locate("personTools"));
        record("02-manage",560);
        QTRY_VERIFY(contained(find("personActions")));
        const auto *menu=find("personActions")->property("contentItem").value<QQuickItem *>();
        auto *tools=locate("personTools");
        QVERIFY(tools && menu);
        const auto action=tools->mapRectToScene(tools->boundingRect());
        const auto area=menu->mapRectToScene(menu->boundingRect());
        QVERIFY(qAbs(action.right()-area.right())<18 && qAbs(area.top()-action.bottom())<22);
        shot("person-menu");
        escape(find("personActions"));
        escape(find("contactDetails"));
        conversation(true);
        for (const auto &mode:QStringList{"create","edit","invite"}) {
            find("groupForm")->setProperty("mode",mode);
            if (mode=="create") {
                QVERIFY(QMetaObject::invokeMethod(find("groupForm"),"open"));
                record("02a-create",400);
                QTRY_VERIFY(contained(find("groupForm")));
            } else open("groupForm");
            if (mode!="edit") {
                QTRY_VERIFY(find("groupForm")->property("loaded").toBool());
                emit p.candidates({lin,yan,"claire","jules","leo","yu","jade"});
            }
            if (mode=="create") {
                auto *name=find("groupName");
                name->setProperty("text",QString(33,QChar(0x6797)));
                QVERIFY(!find("groupForm")->property("ready").toBool());
                QVERIFY(contained(find("groupForm")));
                name->setProperty("text","周末徒步");
                QTRY_VERIFY(locate("invitePerson"));
                click(locate("invitePerson"));
                record("02b-select",340);
                QVERIFY(find("groupForm")->property("ready").toBool());
                auto *filter=locate("filterInvite");
                QVERIFY(filter);
                filter->setProperty("text","南乔");
                QTRY_VERIFY(locate("checkPerson"));
                shot("group-filter");
                QVERIFY(find("groupForm")->property("ready").toBool());
                filter->setProperty("text","");
            }
            if (mode=="invite") {
                QTRY_VERIFY(locate("invitePerson"));
                QVERIFY(!find("groupForm")->property("ready").toBool());
                click(locate("invitePerson"));
                QVERIFY(find("groupForm")->property("ready").toBool());
            }
            if (mode=="invite") {
                const auto list=find("groupForm")->property("choices").value<QJSValue>().toVariant().toList();
                QCOMPARE(list.size(),p.details.size()-3);
                for (const auto &value:list) {
                    const auto id=value.toMap().value("account");
                    QVERIFY(id!=lin && id!=yan && id!="leo");
                }
            }
            shot("group-"+mode);
            escape(find("groupForm"));
        }
        p.groupRows[5]["resend"]=true;
        p.groupRows[5]["mark"]="expired";
        p.refresh();
        QTRY_VERIFY(fits() && bubble("msg5"));
        QPointer<QQuickItem> retry=bubble("msg5");
        auto *resend=find("resendGroup");
        QVERIFY(retry && resend);
        auto *options=retry->findChild<QObject *>("messageMenu");
        QVERIFY(options);
        context(retry->mapToScene(QPointF(12,11)).toPoint());
        QTRY_VERIFY(contained(options));
        QTRY_VERIFY(locate("resendMessage"));
        shot("resend-menu");
        click(locate("resendMessage"));
        record("02c-resend",450);
        QTRY_VERIFY(contained(resend));
        QVERIFY(resend->property("ready").toBool());
        QCOMPARE(resend->property("message").toString(),"msg5");
        QCOMPARE(resend->property("name").toString(),"周末山行计划");
        QVERIFY(!p.resend("msg5"));
        QVERIFY(!p.resend("msg5",3));
        shot("resend");
        p.rooms[room]["epoch"]=5;
        emit p.changed();
        QTRY_VERIFY(!resend->property("ready").toBool());
        QVERIFY(locate("groupChanged"));
        QVERIFY(locate("confirmSheet") && !locate("confirmSheet")->isEnabled());
        QVERIFY(!p.resend("msg5",4));
        shot("resend-changed");
        escape(resend);
        QTRY_VERIFY(resend->property("message").toString().isEmpty());
        p.rooms[room]["canSend"]=false;
        emit p.changed();
        QVERIFY(retry && retry==bubble("msg5"));
        context(retry->mapToScene(QPointF(12,11)).toPoint());
        QTRY_VERIFY(contained(options));
        QTRY_VERIFY(locate("chooseReply"));
        QVERIFY(!locate("resendMessage"));
        escape(options);
        p.rooms[room]["canSend"]=true;
        emit p.changed();
        view->setProperty("page","contacts");
        find("findFriend")->setProperty("text","dawn");
        QTRY_VERIFY(locate("friendRow"));
        view->setProperty("night",true);
        auto *first=locate("friendRow");
        QVERIFY(first);
        const auto pos=first->mapToScene({5,first->height()/2});
        const auto frame=view->grabWindow();
        const auto sample=(pos*(qreal(frame.width())/view->width())).toPoint();
        QVERIFY(frame.rect().contains(sample));
        QVERIFY2(frame.pixelColor(sample).lightnessF()<0.45,"Dark row must paint with dark theme text");
        record("03-friends");
        shot("contacts-dark");
        QTest::keyClick(view,Qt::Key_F,Qt::ControlModifier);
        QTRY_VERIFY(locate("filterFriends")->hasActiveFocus());
        QInputMethodEvent fellow;
        fellow.setCommitString("小满");
        QCoreApplication::sendEvent(locate("filterFriends"),&fellow);
        QTRY_VERIFY(locate("friendRow") && locate("friendRow")->property("modelData").toMap().value("account")==lin);
        auto *contact=locate("friendRow")->findChild<QObject *>("contactMenu");
        QVERIFY(contact);
        QTest::keyClick(view,Qt::Key_F10,Qt::ShiftModifier);
        QTRY_VERIFY(contained(contact));
        QVERIFY(locate("friendRow")->property("candidate").toBool());
        shot("contact-menu");
        escape(contact);
        QTRY_VERIFY(locate("filterFriends")->hasActiveFocus());
        QTest::keyClick(view,Qt::Key_Escape);
        QVERIFY(locate("filterFriends")->property("text").toString().isEmpty());
        find("filterFriends")->setProperty("text","木星");
        shot("no-friends");
        find("filterFriends")->setProperty("text","");
        view->setProperty("page","settings");
        view->setProperty("securityOpen",false);
        QTRY_VERIFY(locate("wallpaper2"));
        record("04-settings");
        shot("settings-dark");
        click(locate("wallpaper2"));
        QTRY_COMPARE(view->property("wallpaper").toInt(),2);
        click(locate("wallpaper1"));
        QTRY_COMPARE(view->property("wallpaper").toInt(),1);
        click(locate("motionSwitch"));
        QTRY_VERIFY(view->property("simplified").toBool());
        click(locate("motionSwitch"));
        QTRY_VERIFY(!view->property("simplified").toBool());
        engine.rootContext()->setContextProperty("reducedMotion",true);
        QTRY_VERIFY(view->property("simplified").toBool());
        shot("system-motion");
        QVERIFY(locate("motionSwitch")->property("checked").toBool());
        QVERIFY(!locate("motionSwitch")->isEnabled());
        QVERIFY(!find("localPreferences")->property("reduced").toBool());
        engine.rootContext()->setContextProperty("reducedMotion",false);
        QTRY_VERIFY(!view->property("simplified").toBool());
        QVERIFY(locate("motionSwitch")->isEnabled());
        QVERIFY(!locate("motionSwitch")->property("checked").toBool());
        click(locate("motionSwitch"));
        QTRY_VERIFY(find("localPreferences")->property("reduced").toBool());
        engine.rootContext()->setContextProperty("reducedMotion",true);
        QTRY_VERIFY(!locate("motionSwitch")->isEnabled());
        engine.rootContext()->setContextProperty("reducedMotion",false);
        QTRY_VERIFY(locate("motionSwitch")->isEnabled());
        QVERIFY(locate("motionSwitch")->property("checked").toBool());
        QCOMPARE(find("chatColors")->property("slide").toInt(),0);
        click(locate("motionSwitch"));
        QTRY_VERIFY(!view->property("simplified").toBool());
        click(locate("nightSwitch"));
        QTRY_VERIFY(!view->property("night").toBool());
        record("05-light",900);
        click(locate("privacyLink"));
        QTRY_VERIFY(locate("alertSelect"));
        shot("privacy");
        click(locate("alertSelect"));
        record("06-privacy");
        QTRY_VERIFY(contained(find("alertSelectPopup")));
        shot("notifications");
        escape(find("alertSelectPopup"));
        click(locate("configureLock"));
        record("07-lock",450);
        QTRY_VERIFY(contained(find("lockForm")));
        shot("app-lock");
        click(locate("lockDuration"));
        record("08-interval");
        QTRY_VERIFY(contained(find("lockDurationPopup")));
        shot("lock-interval");
        escape(find("lockDurationPopup"));
        const auto pin=QUuid::createUuid().toString();
        find("newSecret")->setProperty("text",pin);
        find("repeatSecret")->setProperty("text",pin);
        click(locate("saveLock"));
        QTRY_VERIFY(guard->enabled() && !find("lockForm")->property("visible").toBool());
        QVERIFY(find("newSecret")->property("text").toString().isEmpty());
        click(locate("configureLock"));
        QTRY_VERIFY(contained(find("lockForm")));
        QVERIFY(locate("oldSecret") && !locate("newSecret"));
        shot("lock-manage");
        click(locate("replaceSecret"));
        QTRY_VERIFY(locate("newSecret") && contained(find("lockForm")));
        shot("lock-change");
        click(locate("replaceSecret"));
        find("lockDuration")->setProperty("currentIndex",3);
        find("oldSecret")->setProperty("text",QUuid::createUuid().toString());
        click(locate("saveLock"));
        QCOMPARE(guard->interval(),5);
        QTRY_VERIFY(locate("lockIssue"));
        find("oldSecret")->setProperty("text",pin);
        click(locate("saveLock"));
        QTRY_COMPARE(guard->interval(),15);
        QTRY_VERIFY(!find("lockForm")->property("visible").toBool());
        click(locate("configureLock"));
        QTRY_VERIFY(contained(find("lockForm")));
        find("oldSecret")->setProperty("text",pin);
        click(locate("disableLock"));
        QTRY_VERIFY(contained(find("confirmUnlock")));
        QVERIFY(guard->enabled());
        click(locate("confirmSheet"));
        QTRY_VERIFY(!guard->enabled() && !find("lockForm")->property("visible").toBool());
        click(locate("changePassword"));
        QTRY_VERIFY(contained(find("passwordDialog")));
        shot("password");
        escape(find("passwordDialog"));
        click(locate("generalLink"));
        QTRY_VERIFY(locate("editProfile"));
        click(locate("editProfile"));
        QTRY_VERIFY(contained(find("profileDialog")));
        shot("profile");
        find("about")->setProperty("text",QString(66,QChar(0x4e00)));
        QTRY_VERIFY(locate("profileIssue") && !locate("confirmSheet")->isEnabled());
        shot("profile-error");
        find("about")->setProperty("text","今年多走走");
        QTRY_VERIFY(locate("confirmSheet")->isEnabled());
        escape(find("profileDialog"));
        click(locate("securityLink"));
        QTRY_VERIFY(view->property("securityOpen").toBool());
        QTRY_VERIFY(!p.security.isEmpty());
        shot("pending-security");
        auto *settings=find("settings");
        QVERIFY(settings && !settings->property("reveal").toBool());
        click(locate("advancedLink"));
        QTRY_VERIFY(locate("revealDevice"));
        record("09-diagnostics",580);
        shot("technical");
        click(locate("revealDevice"));
        QTRY_VERIFY(settings->property("reveal").toBool());
        click(locate("backSafety"));
        QTRY_VERIFY(!settings->property("reveal").toBool());
        click(locate("devicesLink"));
        QTRY_VERIFY(locate("signOut"));
        shot("servers");
        view->setProperty("page","chat");
        size(1280,720);
    }
};
QTEST_MAIN(VisualTest)
#include "visual.moc"
