#include "panel.h"

Panel::Panel(const QString &path, bool accounts) : worker(new QObject), accountMode(accounts) {
    worker->moveToThread(&thread);
    connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
    thread.start();
    QMetaObject::invokeMethod(worker,[this,path]{
        wire = new Messenger(path);
        wire->setParent(worker);
        connect(wire,&Messenger::online,this,[this]{state="online"; emit changed();});
        connect(wire,&Messenger::signedIn,this,[this](const QJsonObject &profile){
            this->profile=profile.toVariantMap(); nick=profile.value("name").toString(); emit changed();
        });
        connect(wire,&Messenger::accountEvent,this,[this](const QString &type,const QJsonObject &fields){
            if (type=="search_result") match=fields.value("match").toObject().toVariantMap();
            else { requests=fields.value("requests").toArray().toVariantList(); blocks=fields.value("blocks").toArray().toVariantList(); }
            emit changed();
        });
        connect(wire,&Messenger::stopped,this,[this](QString why){
            state="offline"; notice=why=="closed"?QString{}:why; online.clear(); details.clear();
            match.clear(); requests.clear(); blocks.clear(); profile.clear(); used.clear(); encrypted=false; refresh();
        });
        connect(wire,&Messenger::notice,this,[this](QString why){notice=why; emit changed();});
        connect(wire,&Messenger::roster,this,[this](QJsonArray list){
            online.clear(); details.clear();
            for (const auto &v : list) {
                auto f=v.toObject(); auto id=f.value("account").toString();
                names.insert(id,f.value("name").toString());
                details.insert(id,f.toVariantMap());
                if (f.value("online").toBool(true)) online.insert(id);
            }
            refresh(); inspect();
        });
        connect(wire,&Messenger::updated,this,&Panel::inspect);
        connect(wire,&Messenger::received,this,[this](QString from,QString body){
            used.insert(from);
            if (!reading || peer!=from) ++unread[from];
            append(from,{{"mine",false},{"sender",names.value(from,from)},{"body",body}});
        });
        connect(wire,&Messenger::delivered,this,[this](QString id){
            for (auto &row : history) if (row.value("id")==id) {
                used.insert(row.value("account").toString());
                row["status"]="对方设备已解密"; row["pending"]=false; row["retry"]=false; row["delivered"]=true;
                break;
            }
            refresh(); inspect();
        });
        connect(wire,&Messenger::result,this,[this](QString id,bool ok,QString why){
            for (auto &row : history) if (row.value("id")==id) {
                if (ok) used.insert(row.value("account").toString());
                if (row.value("delivered").toBool()) break;
                if (ok) row["status"]=why=="queued" ? QStringLiteral("服务器已保存 · 待送达") :
                    why=="stored" ? QStringLiteral("服务器已保存 · 等待对方解密") : QStringLiteral("服务器已确认转发 · 等待对方解密");
                else row["status"]=why=="delivery_unknown" ? QStringLiteral("送达结果未知 · 可重试") : QStringLiteral("发送失败 · ")+why;
                row["pending"]=true; row["retry"]=true;
                row["draft"]=!ok && (why=="claim_failed" || why=="session_failed" || why=="no_prekey" ||
                                      why=="session_timeout" || why=="trust_or_connection_required");
                break;
            }
            refresh(); inspect();
        });
        const auto queue = wire->pendingMessages();
        QMetaObject::invokeMethod(this,[this,queue]{
            for (auto it=queue.begin(); it!=queue.end(); ++it) {
                const auto account=it.value().toObject().value("to").toString().section('/',0,0);
                append(account,{{"mine",true},{"sender","本机"},{"id",it.key()},{"body","已保存的密文"},
                                {"status","等待重试"},{"pending",true},{"retry",true}});
            }
        });
    });
}
Panel::~Panel() { thread.quit(); thread.wait(); }

void Panel::login(QString host,int port,QString ca,QString name) {
    if (accountMode) { emit endpoint(host,port,ca,name); return; }
    if (state!="offline") return;
    if (host.isEmpty() || port<1 || port>65535 || ca.isEmpty() || name.trimmed().isEmpty()) {
        notice="请填写服务器、证书和昵称"; emit changed(); return;
    }
    nick=name.trimmed(); notice.clear(); state="connecting";
    emit endpoint(host,port,ca,nick); emit changed();
    QMetaObject::invokeMethod(worker,[this,host,port,ca,name=nick]{wire->login(host,quint16(port),ca,name);});
}
void Panel::loginAccount(QString host,int port,QString ca,QString name,QString user,QString password,bool create) {
    if (!accountMode || state!="offline") return;
    if (host.isEmpty() || port<1 || port>65535 || ca.isEmpty() || user.trimmed().isEmpty() ||
        password.toUtf8().size()<12 || password.toUtf8().size()>256 || (create && name.trimmed().isEmpty())) {
        notice="请填写连接信息、用户名和至少 12 字节的密码"; emit changed(); return;
    }
    notice.clear(); state="connecting"; emit changed();
    QMetaObject::invokeMethod(worker,[this,host,port,ca,name,user,password,create]{
        wire->loginAccount(host,quint16(port),ca,create ? name.trimmed() : QString{},user.trimmed(),password,create);
    });
}
void Panel::changePassword(QString previous,QString password) {
    if (accountMode && state=="online")
        QMetaObject::invokeMethod(worker,[this,previous,password]{wire->changePassword(previous,password);});
}
void Panel::accountAction(QString type,QJsonObject fields) {
    if (accountMode && state=="online")
        QMetaObject::invokeMethod(worker,[this,type,fields]{wire->accountAction(type,fields);});
}
void Panel::search(QString user) {
    match.clear(); emit changed();
    accountAction("search",{{"username",user.trimmed()}});
}
void Panel::relate(QString account,QString action) { accountAction("contact",{{"to",account},{"action",action}}); }
void Panel::edit(QString name,QString avatar,QString bio) { accountAction("profile",{{"name",name.trimmed()},{"avatar",avatar},{"bio",bio}}); }
void Panel::logout() { QMetaObject::invokeMethod(worker,[this]{wire->logout();}); }
void Panel::select(QString id) {
    peer=id; unread.remove(id); trust="loading"; encrypted=false; number.clear(); refresh(); inspect();
}
void Panel::inspect() {
    const auto id=peer;
    if (id.isEmpty() || state!="online") return;
    QMetaObject::invokeMethod(worker,[this,id]{
        const auto status=wire->trust(id), digits=wire->number(id);
        const bool live=wire->session(id);
        QMetaObject::invokeMethod(this,[this,id,status,digits,live]{
            if (peer!=id || state!="online") return;
            trust=status; number=digits; encrypted=live && used.contains(id); emit changed();
        });
    });
}
void Panel::accept() {
    QMetaObject::invokeMethod(worker,[this,id=peer]{if (!wire->accept(id)) emit wire->notice("identity_rejected");});
}
void Panel::verify(QString digits) {
    QMetaObject::invokeMethod(worker,[this,id=peer,digits]{if (!wire->verify(id,digits)) emit wire->notice("number_mismatch");});
}
void Panel::retry(QString id) {
    for (const auto &row : std::as_const(history)) if (row.value("id")==id && row.value("account")==peer) {
        const auto body=row.value("body").toString();
        const bool draft=row.value("draft").toBool();
        QMetaObject::invokeMethod(worker,[this,account=peer,id,body,draft]{
            if (wire->retry(account,id)) return;
            if (draft && !wire->pendingMessages().contains(id)) wire->send(account,body,id);
            else emit wire->notice("retry_unavailable");
        });
        return;
    }
}
bool Panel::room() {
    if (history.size()<512) return true;
    for (auto it=history.begin(); it!=history.end(); ++it) if (!it->value("pending").toBool()) {
        history.erase(it); return true;
    }
    notice="待处理消息已满，请先处理发送失败的消息"; emit changed(); return false;
}
void Panel::append(QString account,QVariantMap row) {
    if (!room()) return;
    row["account"]=account; row["time"]=QTime::currentTime().toString("HH:mm:ss");
    history.append(row); refresh();
}
bool Panel::send(QString body) {
    if (std::count_if(history.cbegin(),history.cend(),[](const auto &row){return row.value("pending").toBool();})>=128) {
        notice="待处理的发送已达上限"; emit changed(); return false;
    }
    if (state!="online" || !(accountMode ? details.contains(peer) : online.contains(peer)) || (trust!="unverified" && trust!="verified") ||
        body.trimmed().isEmpty() || body.toUtf8().size()>8192 || !room()) return false;
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    append(peer,{{"id",id},{"mine",true},{"sender",nick},{"body",body},{"status","等待确认"},{"pending",true}});
    QMetaObject::invokeMethod(worker,[this,account=peer,id,body]{wire->send(account,body,id);}); return true;
}
void Panel::refresh() {
    QSet<QString> retained(details.keyBegin(),details.keyEnd());
    QList<QVariantMap> visible, people;
    for (const auto &row : std::as_const(history)) {
        const auto account=row.value("account").toString(); retained.insert(account);
        if (account==peer) visible.append(row);
    }
    for (auto it=names.begin(); it!=names.end();) {
        if (!retained.contains(it.key())) { unread.remove(it.key()); it=names.erase(it); } else ++it;
    }
    for (const auto &id : retained) people.append({{"account",id},{"name",names.value(id,id)},{"online",online.contains(id)},
                                                  {"avatar",details.value(id).value("avatar")},{"unread",unread.value(id)}});
    std::sort(people.begin(),people.end(),[](const auto &a,const auto &b){return a.value("name").toString()<b.value("name").toString();});
    roster.replace(people); feed.replace(visible); emit changed();
}
