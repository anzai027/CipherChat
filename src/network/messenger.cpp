#include "messenger.h"
#include "secure.h"
#include "spool.h"

namespace {
QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
QString pack(const QByteArray &bytes) { return QString::fromLatin1(bytes.toBase64()); }
QByteArray unpack(const QJsonValue &v) {
    return QByteArray::fromBase64(v.toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
}
}

Messenger::Messenger(const QString &path,bool archive)
    : device(path), historyPath(archive ? path+".history.sqlite" : QString{}), groupsPath(path+".groups") {
    if (!historyPath.isEmpty() && QFileInfo::exists(historyPath))
        history=std::make_unique<History>(historyPath,device.address().account);
    connect(&socket,&QSslSocket::encrypted,this,[this] {
        phase = 2;
        if (!write("hello",profile)) stop("hello_failed");
    });
    connect(&socket,&QSslSocket::readyRead,this,[this] {
        while (phase && socket.bytesAvailable()) {
            Message message;
            auto status = protocol.next(socket,message);
            if (status == Protocol::More) return;
            if (status == Protocol::Invalid) return stop("invalid_frame");
            frame(message);
        }
    });
    connect(&socket,&QSslSocket::disconnected,this,[this]{ stop("disconnected",true); });
    connect(&socket,&QSslSocket::errorOccurred,this,[this](QAbstractSocket::SocketError error){
        stop(socket.errorString(),error!=QAbstractSocket::SslHandshakeFailedError && error!=QAbstractSocket::SslInternalError);
    });
    reconnect.setSingleShot(true);
    connect(&reconnect,&QTimer::timeout,this,[this] {
        credentials={{"mode","resume"},{"username",loginName},{"session",pack(ticket)}};
        login(host,port,ca,loginName);
        if (!phase) { credentials={}; ticket.clear(); }
    });
    connect(&timer,&QTimer::timeout,this,[this] {
        if (phase != 4) return stop(closing ? "logout_unconfirmed" : "connection_timeout",!closing);
        if (queueStatus && lookup.hasExpired()) statuses();
        if (!groupQuery.id.isEmpty() && groupQuery.deadline.hasExpired()) {
            groupQuery={};
            groupQueue.clear();
            emit notice("group_request_timeout");
        }
        for (const auto &id : pending.keys()) if (pending.value(id).hasExpired()) {
            pending.remove(id); emit result(id,false,reliable ? "delivery_unknown" : "ack_timeout");
        }
        for (const auto &id : drafts.keys()) if (drafts.value(id).deadline.hasExpired()) {
            const auto draft = drafts.take(id);
            if (requests.value(draft.peer) == id) requests.remove(draft.peer);
            emit result(id,false,"session_timeout");
        }
    });
}

void Messenger::login(QString host, quint16 port, QString ca, QString name) {
    if (phase) return;
    if (!device.ready()) { emit stopped("device_storage_unavailable"); return; }
    if (!flushHistory()) { emit stopped("history_storage_unavailable"); return; }
    const auto roots = QSslCertificate::fromPath(ca);
    if (roots.isEmpty()) { emit stopped("invalid_ca"); return; }
    const auto key = device.identity();
    if (!key.ok()) { emit stopped("identity_unavailable"); return; }
    auto config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_3);
    config.setCaCertificates(roots);
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    socket.setSslConfiguration(config);
    socket.setReadBufferSize(2 * Protocol::limit);
    profile = {{"account",address()},{"device",device.address().device},{"name",name},{"key",pack(key.data)}};
    phase = 1;
    protocol = {};
    timer.start(5000);
    socket.connectToHostEncrypted(host,port);
}
void Messenger::loginAccount(QString host, quint16 port, QString ca, QString name, QString user,
                             QString password, bool create) {
    if (phase) return;
    reconnect.stop(); attempts=0; ticket.clear(); closing=false;
    this->host=host; this->port=port; this->ca=ca; loginName=user;
    credentials = {{"username",user},{"password",password},{"mode",create ? "register" : "login"}};
    login(host,port,ca,name.isEmpty() ? user : name);
    if (!phase) credentials = {};
}
void Messenger::recoverAccount(QString host,quint16 port,QString ca,QString user,QString password,QString code) {
    if (phase) return;
    reconnect.stop(); attempts=0; ticket.clear(); closing=false;
    this->host=host; this->port=port; this->ca=ca; loginName=user;
    recoveryStock=false;
    credentials={{"username",user},{"password",password},{"mode","recover"},{"recovery",code}};
    login(host,port,ca,user);
    if (!phase) credentials={};
}
void Messenger::changePassword(QString previous, QString password) {
    if (phase != 4 || !write("password",{{"previous",previous},{"password",password}}))
        emit notice("account_unavailable");
}
void Messenger::accountAction(QString type,QJsonObject fields) {
    if (phase!=4 || !write(type,fields)) emit notice("account_unavailable");
}
bool Messenger::groupPin(const GroupMember &member) {
    if (member.account==groupLocal.account) return member==groupLocal;
    const auto account=token(member.account);
    const auto row=people.value(account);
    const auto peer=endpoint(account);
    return !conflicts.contains(account) && peer.device==member.device &&
           row.value("generation")==member.generation && unpack(row.value("key"))==member.key &&
           device.check(peer,member.key)=="known" && device.verified(peer);
}

bool Messenger::groupRequest(const QString &type,QJsonObject fields) {
    if (phase!=4 || !groups || !groups->ready() || !groupQuery.id.isEmpty()) return false;
    const auto id=token(QUuid::createUuid());
    fields.insert("id",id);
    if (!write(type,fields)) return false;
    groupQuery.id=id;
    groupQuery.type=type;
    groupQuery.deadline=QDeadlineTimer(5000);
    return true;
}

void Messenger::listGroups() {
    if (!groupRequest("group_list",{})) emit notice("group_unavailable");
}

void Messenger::syncGroup(const QString &room) {
    const QUuid id(room);
    if (!groups || id.isNull() || token(id)!=room || groupQueue.size()>=128) {
        emit notice("invalid_group_request");
        return;
    }
    if (room!=groupQuery.room && !groupQueue.contains(room)) groupQueue.append(room);
    nextGroup();
}

void Messenger::nextGroup() {
    if (!groups || groupQueue.isEmpty() || !groupQuery.id.isEmpty()) return;
    const auto room=groupQueue.takeFirst();
    const auto state=groups->state(QUuid(room));
    const auto after=state ? state->epoch() : 0;
    if (!groupRequest("group_page",{{"room",room},{"after",after}})) {
        groupQueue.clear();
        emit notice("group_unavailable");
        return;
    }
    groupQuery.room=room;
    groupQuery.after=after;
}

void Messenger::groupAction(const QString &room,const QString &action,const QString &target,
                            const QString &name,const QString &avatar) {
    if (phase!=4 || !groups || !groups->ready() || !groupQuery.id.isEmpty()) {
        emit notice("group_unavailable");
        return;
    }
    const auto state=groups->state(QUuid(room));
    if (action!="create" && !state) { emit notice("group_unknown"); return; }
    if (action=="create" && !room.isEmpty()) { emit notice("invalid_group_request"); return; }
    GroupEvent event{state ? state->group() : QUuid::createUuid(),state ? state->epoch()+1 : 1,
                     state ? state->head() : QByteArray{},groupLocal,action,{},name,avatar,{}};
    if (action=="invite" || action=="replace") {
        const auto row=people.value(target);
        event.target={QUuid(target),row.value("device").toInt(),row.value("generation").toInteger(),
                      unpack(row.value("key"))};
        if (!event.target.valid() || !groupPin(event.target)) {
            emit notice("group_identity_unverified");
            return;
        }
    } else if (state && !target.isEmpty()) {
        const QUuid id(target);
        event.target=action=="cancel" ? state->invites().value(id) : state->members().value(id);
        if (!event.target.valid()) { emit notice("invalid_group_request"); return; }
    }
    const auto proof=device.sign(event.digest());
    event.signature=proof.data;
    GroupState preview=state ? *state : GroupState{};
    if (!proof.ok() || preview.apply(event,[this](const GroupMember &row) { return groupPin(row); })!=
                      GroupState::Result::Applied) {
        emit notice("group_forbidden");
        return;
    }
    if (!groupRequest("group_event",{{"event",event.encode()}})) { emit notice("group_unavailable"); return; }
    groupQuery.room=token(event.group);
    groupQuery.upto=event.epoch;
}

void Messenger::groupFrame(const Message &message) {
    const auto &fields=message.fields;
    if (!groups || groupQuery.id.isEmpty() || fields.value("id")!=groupQuery.id) return;
    auto request=std::exchange(groupQuery,{});
    const auto invalid=[&] {
        groupQueue.clear();
        emit notice("invalid_group_response");
    };
    if (message.type=="group_list" && request.type=="group_list") {
        const auto rooms=fields.value("rooms").toArray();
        if (!fields.value("rooms").isArray() || rooms.size()>128) return invalid();
        QSet<QString> listed;
        for (const auto &row : rooms) {
            const auto room=row.toString();
            if (QUuid(room).isNull() || token(QUuid(room))!=room || listed.contains(room)) return invalid();
            listed.insert(room);
        }
        for (const auto &row : groups->rooms()) {
            const auto room=row.toObject();
            if (room.value("joined")==true || room.value("invited")==true) listed.insert(room.value("room").toString());
        }
        if (listed.size()>128) return invalid();
        groupQueue=listed.values();
        emit groupsChanged(groups->rooms());
        nextGroup();
        return;
    }
    if (fields.value("room")!=request.room) return invalid();
    if (message.type=="group_saved" && request.type=="group_event" && fields.value("epoch")==request.upto) {
        syncGroup(request.room);
        return;
    }
    if (message.type!="group_page" || request.type!="group_page" || !fields.value("events").isArray())
        return invalid();
    const auto events=fields.value("events").toArray();
    const auto upto=fields.value("upto").toInteger(-1);
    if (events.size()>32 || upto<request.after || upto<request.upto || upto>GroupState::revisions ||
        request.after+events.size()>upto || (events.isEmpty() && request.after!=upto)) return invalid();
    for (const auto &row : events) {
        const auto event=GroupEvent::decode(row.toArray());
        if (!event || event->epoch!=request.after+1 || token(event->group)!=request.room) return invalid();
        request.events.append(row);
        ++request.after;
    }
    if (request.after<upto) {
        if (!groupRequest("group_page",{{"room",request.room},{"after",request.after}})) return invalid();
        groupQuery.room=request.room;
        groupQuery.after=request.after;
        groupQuery.upto=upto;
        groupQuery.events=request.events;
        return;
    }
    if (!request.events.isEmpty()) {
        const auto outcome=groups->receive(QUuid(request.room),request.events,
                                            [this](const GroupMember &row) { return groupPin(row); });
        if (outcome==GroupBook::Outcome::Rejected) emit notice("group_identity_or_history_conflict");
        if (outcome==GroupBook::Outcome::Storage) emit notice("group_storage_unavailable");
    }
    emit groupsChanged(groups->rooms());
    nextGroup();
}

QJsonObject Messenger::pendingMessages() const {
    auto rows=device.pending();
    for (const auto &id : rows.keys()) {
        if (device.isRead(id) || rows.value(id).toObject().contains("group")) rows.remove(id);
    }
    return rows;
}
bool Messenger::flushHistory() {
    if (!history) return true;
    if (!history->ready()) return false;
    const auto rows=device.archived();
    for (auto it=rows.begin(); it!=rows.end(); ++it) {
        const auto row=it.value().toObject();
        const auto peer=row.value("peer").toString(), id=row.value("id").toString();
        const bool saved=row.contains("progress") ? history->status(peer,id,row.value("progress").toInt()) :
            history->put(peer,id,row.value("mine").toBool(),row.value("body").toString(),row.value("reply").toString());
        if (!saved) return false;
        device.forget(it.key());
        const auto progress=row.value("progress").toInt();
        if (progress<0) emit result(id,false,progress==-1 ? "message_expired" : "device_replaced");
    }
    if (!rows.isEmpty()) emit historyChanged(history->summary());
    return true;
}
QVariantMap Messenger::historyPage(const QString &account,qint64 before,const QString &search) {
    return history && flushHistory() ? history->page(account,before,search) : QVariantMap{{"error",true}};
}
bool Messenger::historyClear(const QString &account) {
    if (!history || !flushHistory() || !device.checkpoint() || !history->clear(account)) return false;
    emit historyChanged(history->summary()); return true;
}
void Messenger::statuses() {
    QJsonArray rows;
    const auto queue=device.pending();
    for (auto it=queue.begin(); it!=queue.end(); ++it) {
        const auto item=it.value().toObject();
        if (item.contains("group")) continue;
        const auto peer=item.value("to").toString().section('/',0,0);
        if (people.contains(peer)) rows.append(QJsonObject{{"to",peer},{"id",it.key()}});
    }
    lookup=QDeadlineTimer(rows.isEmpty() ? 500 : 15000);
    if (!rows.isEmpty() && !write("message_status",{{"messages",rows}})) emit notice("status_pending");
}

bool Messenger::terminal(const QString &account,const QString &id,const QString &reason) {
    const auto row=device.pending().value(id).toObject();
    if (row.value("to").toString().section('/',0,0)!=account || row.isEmpty()) return true;
    if (!flushHistory() || !device.discard(id,reason=="message_expired" ? -1 : -2,history!=nullptr)) {
        emit notice("history_storage_unavailable"); return false;
    }
    pending.remove(id);
    resumed.remove(id);
    acknowledged.remove(id);
    if (!flushHistory()) { emit notice("history_storage_unavailable"); return false; }
    if (!history && !row.contains("read")) emit result(id,false,reason);
    return true;
}

void Messenger::confirmed(const QString &id,const QString &state) {
    const bool timely=pending.remove(id);
    if (!reliable) {
        if (timely) emit result(id,true,state);
        return;
    }
    const auto row=device.pending().value(id).toObject();
    if (row.isEmpty() || acknowledged.contains(id)) return;
    if (row.contains("read")) {
        if (!device.retireRead(id)) emit notice("history_storage_unavailable");
        return;
    }
    if (history) {
        const auto peer=row.value("to").toString().section('/',0,0);
        if (peer.isEmpty() || !history->status(peer,id,1)) { emit notice("history_storage_unavailable"); return; }
    }
    acknowledged.insert(id);
    emit result(id,true,state);
}
void Messenger::historySeen(const QString &account) {
    if (!history || !reliable || phase!=4 || !session(account)) return;
    for (const auto &original : history->unseen(account)) {
        const auto id=device.markRead(endpoint(account),QUuid(original));
        if (id.isNull() || !history->seen(account,original)) { emit notice("read_pending"); break; }
        if (!retry(account,token(id))) { emit notice("read_pending"); break; }
    }
    emit historyChanged(history->summary());
}
void Messenger::historySettings(const QString &account,bool pinned,bool muted) {
    if (!history) return;
    if (!history->settings(account,pinned,muted)) { emit notice("history_storage_unavailable"); return; }
    emit historyChanged(history->summary());
}
QString Messenger::address() const { return token(device.address().account); }
bool Messenger::write(QString type,QJsonObject fields) { return Protocol::write(socket,{type,fields}); }
bool Messenger::writePeer(QString type,const QString &account,QJsonObject fields) {
    fields.insert("to",account);
    if (accountSession) fields.insert("generation",people.value(account).value("generation"));
    return write(type,fields);
}
void Messenger::logout() {
    reconnect.stop();
    const bool request=phase==4 && !ticket.isEmpty();
    ticket.clear();
    if (request && write("logout",{})) {
        closing=true; phase=5; timer.start(5000);
    } else if (phase) stop("closed");
    else emit stopped("closed");
}
void Messenger::stop(const QString &reason,bool transient) {
    if (!phase) return;
    const bool again=transient && !closing && !ticket.isEmpty() && attempts<6;
    phase = 0;
    timer.stop();
    socket.abort();
    for (const auto &id : pending.keys()) emit result(id,false,reliable ? "delivery_unknown" : reason);
    for (const auto &id : drafts.keys()) emit result(id,false,reliable ? "draft_not_sent" : reason);
    pending.clear(); drafts.clear(); requests.clear(); held.clear(); people.clear(); conflicts.clear();
    credentials = {};
    receipts.clear(); resumed.clear(); acknowledged.clear();
    groups.reset(); groupLocal={}; groupQuery={}; groupQueue.clear();
    reliable=false; accountSession=false; queueStatus=false; recoveryStock=false;
    closing=false;
    if (again) {
        reconnect.start(500<<std::min(attempts++,4));
        emit stopped("reconnecting");
    } else {
        ticket.clear();
        emit stopped(reason);
    }
}
CryptoEngine::Endpoint Messenger::endpoint(const QString &account) const {
    return {QUuid(account),quint8(people.value(account).value("device").toInt())};
}
QString Messenger::number(const QString &account) {
    if (conflicts.contains(account) || !people.contains(account)) return {};
    return QString::fromLatin1(device.number(endpoint(account)).data);
}
QString Messenger::trust(const QString &account) {
    if (conflicts.contains(account)) return "changed";
    if (!people.contains(account) || number(account).isEmpty()) return "new";
    return device.verified(endpoint(account)) ? "verified" : "unverified";
}
bool Messenger::session(const QString &account) {
    return people.contains(account) && !conflicts.contains(account) && device.session(endpoint(account));
}
bool Messenger::verify(const QString &account,const QString &expected) {
    if (!people.contains(account) || conflicts.contains(account) ||
        !device.verify(endpoint(account),expected.toLatin1())) return false;
    emit updated(); return true;
}
bool Messenger::accept(const QString &account) {
    if (!people.contains(account) || conflicts.contains(account)) return false;
    if (!device.trust(endpoint(account),unpack(people.value(account).value("key"))).ok()) return false;
    for (const auto &message : held.take(account)) frame(message);
    emit updated(); return true;
}
bool Messenger::replace(const QString &account) {
    if (phase!=4 || !conflicts.contains(account) || !people.contains(account) || !flushHistory()) return false;
    const auto row=people.value(account);
    const auto previous=device.pending();
    if (accountSession) for (auto it=previous.begin(); it!=previous.end(); ++it)
        if (it.value().toObject().value("to").toString().startsWith(account+"/") &&
            !terminal(account,it.key(),"device_replaced")) return false;
    if (!device.replace(endpoint(account),unpack(row.value("key")))) return false;
    for (auto it=previous.begin(); it!=previous.end(); ++it)
        if (it.value().toObject().value("to").toString().startsWith(account+"/")) pending.remove(it.key());
    for (const auto &id : drafts.keys()) if (drafts.value(id).peer==account) drafts.remove(id);
    requests.remove(account);
    conflicts.remove(account);
    held.remove(account);
    if (reliable) write("pull",{{"from",account}});
    emit updated(); return true;
}
void Messenger::stock() {
    auto bundle = device.issue();
    if (!bundle.ok() || !write("upload",{{"bundle",pack(bundle.data)}})) emit notice("prekey_upload_failed");
}
void Messenger::frame(const Message &message) {
    const auto &f = message.fields;
    const auto id = f.value("id").toString(), from = f.value("from").toString();
    if (message.type == "error") {
        const auto code = f.value("code").toString();
        if (phase != 4) return stop(code);
        if (!groupQuery.id.isEmpty() && groupQuery.id==id) {
            groupQuery={};
            emit notice(code);
            nextGroup();
            return;
        }
        if (code=="message_expired" || code=="device_replaced") {
            const auto peer=device.pending().value(id).toObject().value("to").toString().section('/',0,0);
            terminal(peer,id,code);
            return;
        }
        if (drafts.contains(id)) {
            const auto peer = drafts.value(id).peer;
            requests.remove(peer);
            for (const auto &key : drafts.keys()) if (drafts.value(key).peer == peer) {
                drafts.remove(key); emit result(key,false,code);
            }
        } else if (pending.remove(id)) emit result(id,false,code);
        else emit notice(code);
        return;
    }
    if (phase == 2 && message.type == "challenge") {
        const auto nonce = unpack(f.value("nonce"));
        if (nonce.size() != 32) return stop("invalid_challenge");
        auto proof = device.sign(SecureRouter::digest(profile,nonce,socket.peerCertificate()));
        phase = 3;
        auto fields = credentials.value("mode")=="recover" ? credentials : std::exchange(credentials,{});
        if (fields.value("mode")=="recover" && recoveryStock) {
            QJsonArray materials;
            for (int i=0;i<2;++i) {
                const auto bundle=device.issue();
                if (!bundle.ok()) return stop("prekey_storage");
                materials.append(pack(bundle.data));
            }
            fields.insert("bundles",materials);
        }
        fields.insert("signature",pack(proof.data));
        if (!proof.ok() || !write("proof",fields)) stop("proof_failed");
        return;
    }
    if (phase==3 && message.type=="recover_account") {
        const auto id=QUuid(f.value("account").toString());
        if (credentials.value("mode")!="recover" || recoveryStock || history || id.isNull() ||
            !device.adopt(id)) return stop("recovery_requires_fresh_profile");
        recoveryStock=true;
        profile.insert("account",address());
        phase=2;
        if (!write("hello",profile)) stop("recovery_failed");
        return;
    }
    if (phase == 3 && message.type == "welcome") {
        const int available = f.value("stock").toInt(-1);
        if (available < 0) return stop("invalid_inventory");
        credentials={};
        accountSession=f.value("profile").isObject();
        if (recoveryStock && (available<2 || !accountSession)) return stop("prekey_not_ready");
        recoveryStock=false;
        if (accountSession) {
            if (f.value("profile").toObject().value("account").toString()!=address() || !device.registerAccount())
                return stop("device_storage_unavailable");
            if (!history && !historyPath.isEmpty())
                history=std::make_unique<History>(historyPath,device.address().account);
            if (!flushHistory()) return stop("history_storage_unavailable");
            if (f.value("groups")==true) {
                const auto local=f.value("profile").toObject();
                const auto key=device.identity();
                groupLocal={device.address().account,device.address().device,
                            local.value("generation").toInteger(),key.data};
                if (key.ok() && local.value("device")==device.address().device &&
                    unpack(local.value("key"))==key.data) {
                    auto book=std::make_unique<GroupBook>(groupsPath,groupLocal);
                    if (book->ready()) groups=std::move(book);
                }
                if (!groups) emit notice("group_storage_unavailable");
            }
        }
        phase = 4;
        ticket=unpack(f.value("session")); attempts=0;
        reliable=f.value("reliable").toBool();
        queueStatus=accountSession && reliable && f.value("queue_status").toBool();
        lookup=QDeadlineTimer(1000);
        if (f.value("profile").isObject()) emit signedIn(f.value("profile").toObject());
        if (history) emit historyChanged(history->summary());
        timer.start(200);
        for (int i = available; i < 2; ++i) stock();
        emit online(); return;
    }
    if (phase==5) {
        if (message.type=="logged_out") stop(f.value("revoked").toBool() ? "closed" : "logout_unconfirmed");
        return;
    }
    if (phase != 4) return stop("invalid_response");
    if (message.type.startsWith("group_")) { groupFrame(message); return; }
    if (message.type == "account_result") {
        if (f.contains("session")) ticket=unpack(f.value("session"));
        emit notice(f.value("code").toString()); return;
    }
    if (message.type == "profile_result") { emit signedIn(f.value("profile").toObject()); return; }
    if (message.type == "social" || message.type == "search_result") { emit accountEvent(message.type,f); return; }
    if (message.type == "published") return;
    if (message.type == "message_state" && queueStatus) {
        const auto state=f.value("state").toString();
        if (state=="queued" && device.pending().value(id).toObject().value("to").toString().section('/',0,0)==f.value("to").toString())
            confirmed(id,state);
        if (state=="message_expired" || state=="device_replaced") terminal(f.value("to").toString(),id,state);
        return;
    }
    if (message.type == "roster") {
        const auto list = f.value("devices").toArray();
        if (!f.value("devices").isArray() || list.size() > 128) return stop("invalid_roster");
        QMap<QString,QJsonObject> next;
        QJsonArray contacts;
        for (const auto &item : list) {
            const auto row = item.toObject();
            const auto account = row.value("account").toString();
            if (account == address()) continue;
            const auto ep = CryptoEngine::Endpoint{QUuid(account),quint8(row.value("device").toInt())};
            if (ep.account.isNull() || row.value("device").toInt() < 1 || row.value("device").toInt() > 127 ||
                token(ep.account) != account || next.contains(account) || unpack(row.value("key")).size() != 33)
                return stop("invalid_roster");
            if (accountSession) {
                const auto generation=row.value("generation").toInteger();
                const auto before=people.value(account);
                const auto previous=before.value("generation").toInteger();
                if (generation < 1) return stop("invalid_roster");
                if (generation < previous) {
                    next.insert(account,before);
                    contacts.append(before);
                    continue;
                }
                if (generation == previous && (before.value("key")!=row.value("key") ||
                                               before.value("device")!=row.value("device")))
                    return stop("identity_version_mismatch");
            }
            next.insert(account,row);
            if ((people.contains(account) && (people.value(account).value("key") != row.value("key") || people.value(account).value("device") != row.value("device"))) || device.check(ep,unpack(row.value("key"))) == "changed")
                conflicts.insert(account);
            contacts.append(row);
        }
        people = next;
        if (history && !history->cache(contacts)) emit notice("history_storage_unavailable");
        emit roster(contacts); emit updated();
        if (reliable) {
            const auto queue=device.pending();
            for (auto it=queue.constBegin(); it!=queue.constEnd(); ++it) {
                const auto peer=it.value().toObject().value("to").toString().section('/',0,0);
                if (!resumed.contains(it.key()) && retry(peer,it.key())) resumed.insert(it.key());
            }
        }
        return;
    }
    if (message.type == "ack") {
        if (receipts.contains(id)) {
            const auto receipt=receipts.take(id);
            if (!write("consume",{{"from",receipt.first},{"id",receipt.second}})) emit notice("receipt_pending");
        }
        confirmed(id,f.value("state").toString());
        return;
    }
    if (message.type == "bundle") {
        if (requests.value(from) != id || !drafts.contains(id) || conflicts.contains(from)) return stop("unexpected_bundle");
        requests.remove(from);
        const bool current = !accountSession || f.value("generation")==people.value(from).value("generation");
        const bool ok = current && device.establish(endpoint(from),unpack(f.value("material"))).ok();
        auto keys = drafts.keys();
        std::sort(keys.begin(),keys.end(),[this](const QString &a,const QString &b){
            return drafts.value(a).position < drafts.value(b).position;
        });
        for (const auto &key : keys) if (drafts.value(key).peer == from) {
            const auto draft = drafts.take(key);
            if (ok) transmit(from,key,draft.body,draft.reply); else emit result(key,false,"session_failed");
        }
        emit updated(); return;
    }
    if (message.type == "sealed") {
        if (!people.contains(from) || conflicts.contains(from) || QUuid(id).isNull()) {
            emit notice("identity_conflict"); return;
        }
        if (device.check(endpoint(from),unpack(people.value(from).value("key"))) != "known") {
            if (held[from].size() >= (reliable ? 8 : 4) || held.size() > 32) return stop("unaccepted_message_limit");
            held[from].append(message); emit notice("first_contact"); return;
        }
        const auto cipher = unpack(f.value("cipher"));
        Device::Receipt receipt;
        if (!flushHistory()) { emit notice("history_storage_unavailable"); return; }
        auto result = device.open(endpoint(from),QUuid(id),cipher,&receipt,history!=nullptr);
        if (!flushHistory()) { emit notice("history_storage_unavailable"); return; }
        if (!receipt.cipher.isEmpty()) {
            if (writePeer("sealed",from,{{"id",token(receipt.id)},{"cipher",pack(receipt.cipher)}})) {
                if (reliable) receipts.insert(token(receipt.id),{from,id});
            } else emit notice("receipt_pending");
        } else if (reliable && (receipt.delivered || receipt.read || result.error == CryptoEngine::Error::Duplicate)) {
            if (!write("consume",{{"from",from},{"id",id}})) emit notice("receipt_pending");
        }
        if (receipt.delivered) {
            const auto original=token(receipt.original);
            acknowledged.remove(original);
            emit delivered(original); return;
        }
        if (receipt.read) { emit read(token(receipt.original)); return; }
        if (result.error == CryptoEngine::Error::Duplicate && !receipt.cipher.isEmpty()) return;
        if (!result.ok()) { emit notice(result.error == CryptoEngine::Error::Duplicate ? "duplicate" : "decrypt_failed"); return; }
        emit received(from,QString::fromUtf8(result.data));
        emit receivedMessage(from,id,QString::fromUtf8(result.data),receipt.reply);
        if (!cipher.isEmpty() && cipher.front() == 3) {
            if (!replenished.contains(from) && replenished.size() < 512) { replenished.insert(from); stock(); }
        }
        emit updated(); return;
    }
    stop("invalid_response");
}
QString Messenger::send(const QString &account,const QString &text,QString id,const QString &reply) {
    if (id.isEmpty()) id = token(QUuid::createUuid());
    if (phase != 4 || !people.contains(account) || conflicts.contains(account) || device.check(endpoint(account),unpack(people.value(account).value("key"))) != "known" ||
        text.isEmpty() || text.toUtf8().size() > 8192 || drafts.size()+pending.size() >= 128) {
        emit result(id,false,"trust_or_connection_required"); return id;
    }
    if (session(account)) transmit(account,id,text,reply);
    else {
        drafts.insert(id,{account,text,reply,QDeadlineTimer(5000),++sequence});
        if (!requests.contains(account)) {
            requests.insert(account,id);
            if (!writePeer("claim",account,{{"id",id}})) {
                requests.remove(account); drafts.remove(id); emit result(id,false,"claim_failed");
            }
        }
    }
    return id;
}
void Messenger::transmit(const QString &account,const QString &id,const QString &body,const QString &reply) {
    if (!flushHistory()) { emit result(id,false,"history_storage_unavailable"); return; }
    auto cipher = device.seal(endpoint(account),QUuid(id),body.toUtf8(),history!=nullptr,reply);
    if (!flushHistory()) { emit result(id,false,"history_storage_unavailable"); return; }
    if (!cipher.ok()) emit result(id,false,"encrypt_failed");
    else if (!retry(account,id)) emit result(id,false,reliable ? "delivery_unknown" : "encrypt_or_write_failed");
}
bool Messenger::retry(const QString &account,const QString &id) {
    if (phase != 4 || !people.contains(account) || conflicts.contains(account) || !flushHistory()) return false;
    const auto created=device.pending().value(id).toObject().value("created").toInteger();
    if (accountSession && created>0 && QDateTime::currentSecsSinceEpoch()-created>=Spool::lifetime) return false;
    const auto bytes = device.retry(endpoint(account),QUuid(id));
    if (bytes.isEmpty() || !writePeer("sealed",account,{{"id",id},{"cipher",pack(bytes)}})) return false;
    pending.insert(id,QDeadlineTimer(5000)); return true;
}
