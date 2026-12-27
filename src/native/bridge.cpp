#include "bridge.h"
#include "panel.h"
#if defined(Q_OS_IOS) || defined(CIPHERCHAT_SIMULATOR)
#include "apple.h"
#endif
#include <QCoreApplication>
#include <QDir>
#include <QHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QStandardPaths>
#include <QThread>

namespace {
QJsonObject values(const QObject &source,const QByteArray &names) {
    QJsonObject out;
    for (const auto &name:names.split(' '))
        out.insert(QString::fromLatin1(name),QJsonValue::fromVariant(source.property(name.constData())));
    return out;
}

// 账号目录中的协议公钥和设备记录不传给界面。
QJsonValue person(QJsonValue input) {
    if (input.isArray()) {
        QJsonArray filtered;
        for (auto value:input.toArray()) filtered.append(person(value));
        return filtered;
    }
    const auto source=input.toObject();
    QJsonObject result;
    for (const auto *name:{"account","username","name","avatar","bio","online","incoming","muted","pinned",
                           "invited","role","trust","contact","changed","verified","unread","last"}) {
        const auto key=QString::fromLatin1(name);
        if (source.contains(key)) result[key]=source.value(key);
    }
    return result;
}

QJsonObject channel(const QVariantMap &values,bool details) {
    QJsonObject item;
    static const auto names=QByteArray("key name username avatar account room pinned muted last unread group "
        "joined invited dissolved canSend role author filename preview kind mark online").split(' ');
    for (const auto &field:names) {
        const auto name=QString::fromLatin1(field);
        if (values.contains(name)) item[name]=QJsonValue::fromVariant(values.value(name));
    }
    if (details && values.contains("epoch")) item["epoch"]=values.value("epoch").toString();
    for (const auto *field:{"members","pending","faces"}) {
        const auto name=QString::fromLatin1(field);
        if (values.contains(name) && (details || name=="faces"))
            item[name]=person(QJsonValue::fromVariant(values.value(name)));
    }
    return item;
}

QVariantMap row(Rows *rows,int i) {
    return rows->data(rows->index(i),Qt::UserRole).toMap();
}

QJsonObject changed(const QJsonArray &before,const QJsonArray &after) {
    QHash<QString,QJsonObject> prior;
    prior.reserve(before.size());
    for (const auto &value:before) {
        const auto item=value.toObject();
        prior.insert(item.value("key").toString(),item);
    }
    bool moved=before.size()!=after.size();
    QJsonArray items;
    for (qsizetype i=0;i<after.size();++i) {
        const auto item=after.at(i).toObject();
        const auto id=item.value("key").toString();
        if (!moved && before.at(i).toObject().value("key").toString()!=id) moved=true;
        if (prior.value(id)!=item) items.append(item);
    }
    // 置顶或收到来信导致重新排序时，只额外发送标识序列。
    QJsonObject result{{"items",items}};
    if (moved) {
        QJsonArray order;
        for (const auto &value:after) order.append(value.toObject().value("key"));
        result["order"]=order;
    }
    return result;
}

QJsonArray list(Rows *rows) {
    QJsonArray result;
    for (int i=0;i<rows->rowCount();++i) result.append(channel(row(rows,i),false));
    return result;
}
}

namespace Mobile {
bool prepare(const QString &path) {
    if (path.isEmpty() || !QDir::isAbsolutePath(path) || !QDir().mkpath(path+"/scratch") ||
        !QSqlDatabase::isDriverAvailable("QSQLITE") || !QSslSocket::supportsSsl() ||
        !QSslSocket::isProtocolSupported(QSsl::TlsV1_3)) return false;
    // 仅清理由上一次应用进程在专用目录留下的临时文件。
    const QDir scratch(path+"/scratch");
    if (QFileInfo(scratch.path()).isSymLink()) return false;
    for (const auto &name:scratch.entryList({"job-??????"},QDir::Dirs|QDir::NoSymLinks)) {
        QDir child(scratch.filePath(name));
        if (child.canonicalPath().startsWith(scratch.canonicalPath()+"/") && !child.removeRecursively()) return false;
    }
    return true;
}

Bridge::Bridge(QString folder,Output output)
    :root(std::move(folder)),publish(std::move(output)),guard(root+"/privacy.vault") {
    timer.setSingleShot(true);
    timer.setInterval(12);
    connect(&timer,&QTimer::timeout,this,&Bridge::state);
    connect(&guard,&Guard::changed,this,&Bridge::update);
    connect(&guard,&Guard::switched,this,[this] {
        if (guard.locked()) {
            if (panel) {
                panel->setReading(false);
                panel->cancelFile();
                if (phone) phone->discardRoot();
            }
            wipe();
            state();
        } else if (panel) {
            wipe();
            state();
        } else QTimer::singleShot(0,this,&Bridge::reset);
    });
}

Bridge::~Bridge() {
    timer.stop();
    phone.reset();
    panel.reset();
}

void Bridge::wipe() {
    ++epoch;
    if (phone) phone->cancelSelection();
    events={};
    prior={};
    feed.clear();
    current.clear();
    pending.clear();
    ticket={};
    candidates.clear();
    full=dirty=true;
}

void Bridge::start() { reset(); }

void Bridge::reset() {
    wipe();
    signedIn=false;
    prefs.reset();
    phone.reset();
    panel.reset();
    failure.clear();
    phone=std::make_unique<Phone>(root,guard);
    connect(phone.get(),&Phone::changed,this,[this] {
        if (!signedIn && !phone->busy()) fingerprint=phone->prints().value(2);
        update();
    });
    connect(phone.get(),&Phone::reload,this,[this] {
        // 返回事件循环后再释放触发信号的对象。
        QTimer::singleShot(0,phone.get(),[this] { reset(); });
    });
    if (!guard.locked()) {
        if (!phone->prepare()) failure="无法安全打开连接资料，请保留原数据";
        else replace();
    }
    state();
}

void Bridge::replace() {
    const auto path=phone->profile();
    if (path.isEmpty() || !QDir().mkpath(path) || QFileInfo(path).isSymLink()) {
        failure="无法安全打开设备目录";
        return;
    }
    const auto vault=path+"/device.vault";
#ifdef Q_OS_IOS
    if (!Apple::protect(path)) {
        failure="无法保护设备目录，请解锁设备后重试。";
        return;
    }
#endif
    // 旧资料不完整时，在创建设备对象前停止，避免生成另一套身份或空历史。
    const QFileInfo identity(vault),history(vault+".history.sqlite"),secret(vault+".history.sqlite.key");
    const auto files=QDir(path).entryList({"device.vault.history.sqlite*","device.vault.groups","device.vault.portraits.vault"},
                                           QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);
    const bool known=!phone->username().isEmpty();
    if (identity.isSymLink() || (identity.exists() && (!identity.isFile() || !identity.size())) ||
        (!identity.exists() && (known || !files.isEmpty()))) {
        failure="旧资料缺少设备身份，已停止打开。请保留应用和原签名。";
        return;
    }
    if (history.isSymLink() || secret.isSymLink() || history.exists()!=secret.exists() ||
        (history.exists() && (!history.isFile() || !history.size() || !secret.isFile() || !secret.size())) ||
        (!history.exists() && (known || files.filter("device.vault.history.sqlite").size()>0))) {
        failure="本机历史或密钥不完整。请保留原应用和数据，不要重新注册。";
        return;
    }
    prefs=std::make_unique<QSettings>(vault+".connection.ini",QSettings::IniFormat);
    prefs->beginGroup("mobile");
    panel=std::make_unique<Panel>(vault,true,root+"/scratch");
    panel->setReading(false);
    phone->bind(panel.get());
    fingerprint=phone->prints().value(2);
    configured=!phone->host().isEmpty() && !fingerprint.isEmpty();
    auto client=panel.get();
    auto device=phone.get();
    connect(client,&Panel::changed,this,&Bridge::refresh);
    connect(client->artwork(),&Art::changed,this,[this]{ portraits=true; update(); });
    observe(client->conversations());
    observe(client->messages());
    observe(client->contacts());
    connect(client,&Panel::banner,this,[this](const QString &message){
        if (active && phone->level()!=3) add("banner",{message});
    });
#ifdef CIPHERCHAT_SIMULATOR
    Apple::observe(client,device,&guard);
#endif
    connect(device,&Phone::toast,this,&Bridge::error);
    connect(client,&Panel::feedback,this,[this](QString text,QString){ error(text); });
    connect(device,&Phone::tested,this,[this](bool ok,QString text){ add("tested",{ok,text}); });
    connect(device,&Phone::display,this,[this](QUrl url,QString name,bool previous,bool next){
        add("preview",{url.toLocalFile(),name,previous,next});
    });
    connect(client,&Panel::located,this,[this](int index,QString id,QString author,int offset,int length){
        add("located",{index,id,author,offset,length,target()});
    });
    connect(client,&Panel::candidates,this,[this](QStringList ids){ candidates=ids; update(); });
    connect(client,&Panel::groupSent,this,[this](const QString &id,const QString &,bool ok){
        if (pending!="g/"+id) return;
        add("sent",{ticket,ok,pending});
        if (!ok) error("群消息未发送，请检查成员状态后再试");
        pending.clear();
        ticket={};
    });
    connect(client,&Panel::roomCreated,this,[this](QString id){ add("room",{id}); });
    connect(client,&Panel::codeReady,this,[this](QString id,QString digits,QString image){
        if (id==panel->property("peer") && digits==panel->property("number") && !digits.isEmpty())
            add("qr",{id,digits,image});
    });
    connect(client,&Panel::compared,this,[this](QString id,QString digits,bool ok){
        if (id==panel->property("peer") && digits==panel->property("number")) add("compared",{id,digits,ok});
    });
}

void Bridge::refresh() {
    const auto status=panel->property("state").toString();
    if (status=="offline" && signedIn) {
        signedIn=false;
        panel->setReading(false);
        wipe();
    }
    if (status=="online") signedIn=true;
    update();
}

void Bridge::observe(Rows *rows) {
    auto change=[this,rows] {
        if (panel && rows==panel->messages()) dirty=true;
        if (panel && rows==panel->contacts()) roster=true;
        if (panel && rows==panel->conversations()) threads=true;
        update();
    };
    connect(rows,&Rows::modelReset,this,change);
    connect(rows,&Rows::rowsInserted,this,change);
    connect(rows,&Rows::rowsRemoved,this,change);
    connect(rows,&Rows::rowsMoved,this,change);
    connect(rows,&Rows::dataChanged,this,change);
}

void Bridge::focus(bool shown,bool background) {
    active=shown;
#ifdef Q_OS_IOS
    if (shown) inspect=true;
#endif
    if (!active && panel) panel->setReading(false);
    if (background) guard.lock();
    if (shown) update();
}

#ifdef Q_OS_IOS
void Bridge::drop(std::shared_ptr<Apple::Drop> offer,const QString &key,int token) {
    if (!active || !signedIn || guard.locked() || !panel || !phone || token!=epoch ||
        key.isEmpty() || key!=target() || !failure.isEmpty()) return;
    phone->drop(std::move(offer));
}
#endif

void Bridge::touch() { guard.touch(); }
void Bridge::request() { full=dirty=true; update(); }
void Bridge::update() { if (!timer.isActive()) timer.start(); }
void Bridge::add(QString name,QJsonArray args) {
    if (guard.locked() || events.size()>=64) return;
    events.append(QJsonObject{{"type",name},{"args",args}});
    update();
}
void Bridge::error(const QString &message) { if (!message.isEmpty()) add("toast",{message}); }
QString Bridge::target() const {
    if (!panel) return {};
    const auto peer=panel->property("peer").toString();
    return peer.isEmpty() ? QString{} : (panel->property("groupSelected").toBool() ? "g/" : "p/")+peer;
}

QJsonObject Bridge::collect() {
    QJsonObject out{{"epoch",epoch},{"failure",failure},{"signedIn",signedIn && !guard.locked()},
                    {"guard",values(guard,"enabled locked minutes warning")}};
#ifdef Q_OS_IOS
    auto lock=out.value("guard").toObject();
    if (inspect) { biometrics=guard.supported(); inspect=false; }
    lock["supported"]=biometrics;
    lock["enrolled"]=guard.enrolled();
    out["guard"]=lock;
#endif
    if (guard.locked() || !panel || !phone || !prefs) return out;
    auto device=values(*phone,"host port mode local username selectedRoot busy pending notifications needsLocal");
    device["level"]=phone->level();
#ifdef Q_OS_IOS
    if (phone->pending()) device["selection"]=QJsonArray::fromVariantList(phone->selection());
#endif
    device["configured"]=configured;
    if (!signedIn) device["fingerprint"]=fingerprint;
    device["theme"]=prefs->value("theme",0).toInt();
    device["wallpaper"]=prefs->value("wallpaper",1).toInt();
    device["reduced"]=prefs->value("reduced",false).toBool();
    device["dynamic"]=prefs->value("dynamic",false).toBool();
    out["device"]=device;
    out["key"]=target();
    auto chat=values(*panel,"state nick problem warning peer title trust number encrypted quote recipientName "
        "older detached moreMatches contactsReady groupsReady groupSelected fileBusy fileRetry "
        "fileElsewhere fileStatus fraction looking keyword searched searchFailed");
    // 附件入口与真正发送时使用同一份收件人检查。
    chat["attachments"]=!panel->destination().isEmpty();
    out["chat"]=chat;
    if (!signedIn) return out;
    out["people"]=full || roster || !prior.contains("people") ? list(panel->contacts()) : prior.value("people").toArray();
    out["candidates"]=QJsonArray::fromStringList(candidates);
    for (const char *name:{"profile","requests","blocks","match","contact","groupFriends"})
        out[QString::fromLatin1(name)]=person(QJsonValue::fromVariant(panel->property(name)));
    out["group"]=channel(panel->group(),true);
    const auto pick=[](const QVariantMap &source,const QByteArray &fields){
        QJsonObject result;
        for (const auto &field:fields.split(' ')) {
            const auto name=QString::fromLatin1(field);
            if (source.contains(name)) result[name]=QJsonValue::fromVariant(source.value(name));
        }
        return result;
    };
    const auto select=[&](const char *key,const QByteArray &fields) {
        QJsonArray entries;
        for (const auto &value:panel->property(key).toList()) entries.append(pick(value.toMap(),fields));
        return entries;
    };
    out["messageInfo"]=pick(panel->property("messageInfo").toMap(),"sent mark group");
    out["targetDetails"]=select("targetDetails","account name avatar username progress state id");
    out["matches"]=select("matches","sender time body id author");
    const auto info=panel->property("security").toMap();
    auto security=pick(info,"client server tls certificate identity archive stock signedAt failed pending");
    if (info.contains("checks")) security["checks"]=person(QJsonValue::fromVariant(info.value("checks")));
    out["security"]=security;
    const auto inbox=full || threads || !prior.contains("inbox") ?
        list(panel->conversations()) : prior.value("inbox").toArray();
    out["inbox"]=inbox;
    const bool unchanged=!full && !portraits && !threads && !roster && prior.contains("photos") &&
        out.value("groupFriends")==prior.value("groupFriends") && out.value("key")==prior.value("key");
    roster=threads=portraits=false;
    if (unchanged) {
        out["photos"]=prior.value("photos");
        return out;
    }
    QJsonObject photos;
    const auto addPhoto=[&](const QString &key){
        if (key.size()<=2 || photos.contains(key)) return;
        const auto photo=panel->artwork()->portrait(key);
        if (!photo.isEmpty()) photos[key]=photo;
    };
    for (const auto &value:inbox) addPhoto(value.toObject().value("key").toString());
    for (const auto &value:out["groupFriends"].toArray())
        addPhoto("p/"+value.toObject().value("account").toString());
    addPhoto("p/"+out["profile"].toObject().value("account").toString());
    addPhoto(target());
    out["photos"]=photos;
    return out;
}

void Bridge::messages(QJsonObject &delta) {
    const auto id=target();
    if ((!dirty && id==current) || !panel || guard.locked() || !signedIn) return;
    auto rows=panel->messages();
    QList<QVariantMap> next;
    next.reserve(rows->rowCount());
    for (int i=0;i<rows->rowCount();++i) next.append(row(rows,i));
    const int before=int(feed.size()),after=int(next.size());
    int first=0,last=0;
    if (!full && current==id) {
        const auto common=qMin(before,after);
        while (first<common && feed.at(first)==next.at(first)) ++first;
        while (last<common-first && feed.at(before-last-1)==next.at(after-last-1)) ++last;
    }
    if (full || current!=id || first!=before || first!=after) {
        // 相同的首尾不跨桥传输，单个已读回执通常只改一行。
        QJsonArray batch;
        static const auto names=QByteArray("id author sender avatar mine stamp time body file media bytes fileVerified "
            "fileLocal fileSource reply citation mark status retry resend version divider boundary byline "
            "joinedAbove joinedBelow pending read delivered").split(' ');
        for (int i=first;i<after-last;++i) {
            QJsonObject item;
            const auto &entry=next.at(i);
            for (const auto &key:names) {
                const auto name=QString::fromLatin1(key);
                if (entry.contains(name)) item[name]=QJsonValue::fromVariant(entry.value(name));
            }
            const auto size=entry.value("fileSize").toSize();
            if (!size.isEmpty() && size.width()<=248 && size.height()<=156 &&
                (item.value("fileVerified").toBool() || item.value("fileLocal").toBool()) &&
                !item.value("fileSource").toString().isEmpty()) {
                item["width"]=size.width();
                item["height"]=size.height();
            }
            item["key"]=id+"/"+item.value("author").toString()+"/"+item.value("id").toString();
            batch.append(item);
        }
        delta["patch"]=QJsonObject{{"start",first},{"tail",last},{"items",batch}};
    }
    dirty=false;
    current=id;
    feed.swap(next);
}

void Bridge::state() {
    timer.stop();
    const auto snapshot=collect();
    QJsonObject delta;
    for (auto it=snapshot.constBegin();it!=snapshot.constEnd();++it) {
        const auto old=prior.value(it.key());
        if (!full && it.value()==old) continue;
        if (!full && it.key()=="inbox" && old.isArray())
            delta["threads"]=changed(old.toArray(),it.value().toArray());
        else delta.insert(it.key(),it.value());
    }
    messages(delta);
    if (!events.isEmpty()) { delta["events"]=events; events={}; }
    if (delta.isEmpty()) return;
    delta["v"]=1;
    delta["reset"]=full;
    full=false;
    prior=snapshot;
    publish(QJsonDocument(delta).toJson(QJsonDocument::Compact));
}

void Bridge::call(const QByteArray &input) {
    if (input.isEmpty() || input.size()>128*1024 || QThread::currentThread()!=thread()) return;
    const auto obj=QJsonDocument::fromJson(input).object();
    const auto cmd=obj.value("cmd").toString();
    const auto args=obj.value("args").toArray();
    if (obj.value("v")!=1 || cmd.size()>32 || args.size()>6) return;
    if (cmd=="refresh") return request();
    if (cmd=="focus") return focus(args.at(0).toBool(),args.at(1).toBool());
    if (cmd=="touch") return touch();
    if (obj.value("epoch").toInt(-1)!=epoch) return request();
    if (guard.locked()) {
        #ifdef Q_OS_IOS
        if (cmd=="face" && active) guard.face();
#endif
        if (cmd=="unlock" && active && args.at(0).isString()) guard.unlock(args.at(0).toString());
        return;
    }
    if (!phone || !panel || !failure.isEmpty()) return;
    const auto key=obj.value("key").toString();
    if (cmd=="send" && (!active || !signedIn || key.isEmpty() || key!=target())) {
        // 拒绝旧页面的提交时也要解除原草稿的等待状态。
        if (key.size()<=128 && args.at(1).isString() && args.at(1).toString().size()<=64)
            add("sent",{args.at(1),false,key});
        if (active) error("会话已切换，未发送消息");
        return;
    }
    if (cmd!="select" && key!=target()) {
        // 旧页面退出时的可见性通知不能改变新会话的已读状态。
        if (cmd=="reading") return;
        error("会话已切换，请重新操作");
        return request();
    }
    execute(cmd,args);
    update();
}

void Bridge::execute(const QString &cmd,const QJsonArray &args) {
    auto str=[&](int i){ return args.at(i).toString(); };
    auto flag=[&](int i){ return args.at(i).toBool(); };
    auto num=[&](int i){ return args.at(i).toInt(-1); };
    const auto a=str(0),b=str(1),c=str(2);
    auto &chat=*panel;
    const auto peer=chat.property("peer").toString();
    const auto digits=chat.property("number").toString();
    if (cmd=="discardRoot" && !signedIn) phone->discardRoot();
    else if (cmd=="lock") guard.lock();
    else if (!active && cmd!="reading" && cmd!="release") return;
    else if (cmd=="resetForm" && !signedIn) chat.resetForm();
    else if (cmd=="login" && !signedIn && num(3)>=0 && num(3)<=2) {
        if (!chat.passwordIssue(b).isEmpty()) return error("密码需为 12 至 256 字节");
        phone->login(a,b,c,num(3),str(4));
    }
    else if (cmd=="connection" && !signedIn && num(0)==2) {
        const auto current=phone->prints().value(2);
        // 只保存界面刚显示过的证书，防止选择器晚到的结果替换已核对的证书。
        if (current.isEmpty() || current!=str(3) || current!=fingerprint) {
            fingerprint=current;
            update();
            return error("证书已变化，请重新核对指纹后保存");
        }
        phone->configure(2,b,num(2));
    }
    else if (cmd=="probe") phone->probe();
    else if (cmd=="local") phone->allowLocal();
    else if (cmd=="prints" && !signedIn) {
        fingerprint=phone->prints().value(2);
        update();
    }
    else if (cmd=="pick" && (a=="certificate")!=signedIn) {
        // 匹配二维码会直接完成核验，打开照片前先核对确认时的对象和号码。
        if (a=="qr") {
            const auto trust=chat.property("trust").toString();
            if (args.size()!=4 || !flag(3) || b.isEmpty() || b!=peer || digits.size()!=60 || c!=digits ||
                chat.property("state")!="online" || chat.property("groupSelected").toBool() ||
                (trust!="verified" && trust!="unverified"))
                return error("请重新核对对方的安全号码和图片来源");
        }
        phone->choose(a,b);
    }
    else if (cmd=="prefs" && (a=="theme" || a=="wallpaper") && num(1)>=0 && num(1)<=(a=="theme" ? 2 : 3)) {
        prefs->setValue(a,num(1));
        prefs->sync();
    } else if (cmd=="prefs" && (a=="reduced" || a=="dynamic") && args.at(1).isBool()) {
        prefs->setValue(a,flag(1));
        prefs->sync();
    } else if (!signedIn) return;
    else if (cmd=="logout") chat.logout();
    else if (cmd=="password") {
        const auto issue=chat.passwordIssue(b);
        if (issue.isEmpty()) chat.changePassword(a,b);
        else error(issue);
    } else if (cmd=="guard" && guard.configure(a,b,num(2),flag(3))) add("saved");
    #ifdef Q_OS_IOS
    else if (cmd=="biometrics" && active && args.at(1).isBool()) guard.biometrics(a,flag(1));
#endif
    else if (cmd=="notification") phone->level(num(0));
    else if (cmd=="permit") phone->request();
    else if (cmd=="edit") {
        const auto issue=chat.profileIssue(a,b,c);
        if (issue.isEmpty()) chat.edit(a,b,c); else error(issue);
    } else if (cmd=="resetPhoto") error(chat.artwork()->replace(a,{}));
    else if (cmd=="audit") chat.audit();
    else if (cmd=="search") chat.search(a);
    else if (cmd=="relate" && QStringList{"request","accept","reject","block","unblock","remove"}.contains(b))
        chat.relate(a,b);
    else if (cmd=="filter") chat.filter(a,b);
    else if (cmd=="select") {
        if (a.isEmpty() || a.size()>64 || !args.at(1).isBool()) return;
        chat.setReading(false);
        candidates.clear();
        if (flag(1)) chat.selectGroup(a); else chat.select(a);
    } else if (cmd=="reading") chat.setReading(active && flag(0));
    else if (cmd=="mark") chat.markRead(a);
    else if (cmd=="configure") chat.configure(a,flag(1),flag(2));
    else if (cmd=="clear" && flag(1)) chat.clearConversation(a);
    else if (cmd=="prepare") { candidates.clear(); chat.prepareGroup(); }
    else if (cmd=="create") {
        const auto issue=chat.groupIssue(a,b);
        const auto people=args.at(2).toArray();
        if (!issue.isEmpty()) return error(issue);
        if (people.size()>19 || people.isEmpty()) return error("请选择 1 至 19 位好友");
        QStringList ids;
        for (const auto &item:people) {
            if (!item.isString() || !candidates.contains(item.toString()) || ids.contains(item.toString()))
                return error("成员状态已变化，请刷新后再试");
            ids.append(item.toString());
        }
        chat.createGroup(a,b,ids);
    } else if (cmd=="cancelFile") chat.cancelFile();
    else if (cmd=="retryFile") chat.retryFile();
    else if (cmd=="dismiss") chat.dismissFile();
    else if (cmd=="resume") phone->resume(flag(0));
    else if (cmd=="acknowledge") chat.acknowledge();
    else if (cmd=="copy") phone->copy(a);
    else if (peer.isEmpty()) return;
    else if (cmd=="settings") chat.settings(flag(0),flag(1));
    else if (cmd=="group") {
        if (!QStringList{"accept","decline","invite","cancel","promote","demote","replace","transfer",
                        "remove","edit","sync","dissolve","leave"}.contains(a)) return;
        // 界面确认后到达的成员更新也会使旧指令失效。
        if (a!="sync") {
            const auto version=str(4);
            if (args.size()!=5 || version.isEmpty() || version!=chat.group().value("epoch").toString())
                return error("群资料已变化，请重新打开后确认");
        }
        if (a=="edit") {
            const auto issue=chat.groupIssue(c,str(3));
            if (!issue.isEmpty()) return error(issue);
        }
        chat.groupAction(a,b,c,str(3));
    } else if (cmd=="send") {
        const bool group=chat.property("groupSelected").toBool();
        const bool ready=active && (!group || !chat.submitting());
        const bool accepted=ready && chat.send(a);
        if (ready && group && chat.submitting()) {
            ticket=args.at(1);
            pending=target();
            return;
        }
        add("sent",{args.at(1),accepted,target()});
        if (!accepted) error("消息未发送，请检查连接、身份和消息长度");
    } else if (cmd=="quote") chat.quoteMessage(a,b);
    else if (cmd=="reference") chat.follow(a,b,c);
    else if (cmd=="erase" && flag(2)) chat.erase(a,b);
    else if (cmd=="retry") chat.retry(a);
    else if (cmd=="resend") chat.resend(a,args.at(1).toInteger());
    else if (cmd=="details") chat.groupDetails(a);
    else if (cmd=="retryTarget") chat.retryTarget(a);
    else if (cmd=="receive") phone->receive(a,b,flag(2));
    else if (cmd=="release") phone->release(qBound(-1,num(0),1));
    else if (cmd=="save") phone->savePreview();
    else if (cmd=="older") chat.olderHistory();
    else if (cmd=="latest") chat.latestHistory();
    else if (cmd=="history") chat.searchHistory(a,flag(1));
    else if (cmd=="hit") {
        const auto index=num(1);
        const auto match=chat.property("matches").toList().value(index).toMap();
        // 同一页的结果可能已更新，校验发送者和消息编号后再定位。
        if (c.isEmpty() || c!=match.value("id").toString() || str(3)!=match.value("author").toString() ||
            !chat.openHit(a,index)) error("请刷新搜索结果");
    } else if (cmd=="accept" && chat.property("trust")=="new") chat.accept();
    else if (cmd=="replace" && a==peer && flag(1) && chat.property("trust")=="changed") chat.replaceContact(peer);
    else if (cmd=="verify" && !a.isEmpty() && digits==a && flag(1)) chat.verify(a);
    else if (cmd=="qr" && !a.isEmpty() && digits==a) chat.fingerprint(peer,digits);
}
}
