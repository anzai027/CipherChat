#include "probe.h"
#include "messenger.h"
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
    if (archive && device.ready() && history && history->ready()) cleanupFiles();
    connect(&socket,&QSslSocket::encrypted,this,[this] {
        probe::point("client.tls");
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
        const bool handshake=error==QAbstractSocket::SslHandshakeFailedError;
        const bool secure=handshake || error==QAbstractSocket::SslInternalError;
        if (!secure) return stop("network_offline",true);
        stop(socket.sslHandshakeErrors().isEmpty() ? "secure_connection_failed" : "certificate_rejected");
    });
    reconnect.setSingleShot(true);
    connect(&reconnect,&QTimer::timeout,this,[this] {
        ++attempts;
        credentials={{"mode","resume"},{"username",loginName},{"session",pack(ticket)}};
        login(host,port,ca,loginName);
        if (!phase) { credentials={}; ticket.clear(); }
    });
    connect(&timer,&QTimer::timeout,this,[this] {
        if (phase != 4) probe::point("client.timeout",{},{},{},phase);
        if (phase != 4) return stop(closing ? "logout_unconfirmed" : "connection_timeout",!closing);
        if (!uploadId.isEmpty() && timeout.hasExpired()) publishKey();
        if (refresh.hasExpired()) {
            refresh=QDeadlineTimer(60000);
            if (uploadId.isEmpty() && !write("inventory",{})) emit notice("inventory_failed");
        }
        if (!blobId.isEmpty() && blobDeadline.hasExpired()) {
            const auto id=std::exchange(blobId,{});
            emit blobResult("error",{{"id",id},{"code","blob_timeout"}});
        }
        if (queueStatus && lookup.hasExpired()) statuses();
        if (groups && groupPoll.hasExpired()) {
            groupResume();
        }
        if (groupIntent && groupQuery.id.isEmpty() && inviteDelay.hasExpired()) {
            const auto request=std::exchange(groupIntent,std::nullopt);
            groupAction(request->room,request->action,request->target,request->name,request->avatar);
        } else if (!createdRoom.isEmpty() && !invitations.isEmpty() && groupQuery.id.isEmpty() &&
            inviteDelay.hasExpired() && groups && groups->state(QUuid(createdRoom)))
            groupAction(createdRoom,"invite",invitations.takeFirst());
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
    QFile source(ca);
    if (!source.open(QIODevice::ReadOnly) || source.size()<=0 || source.size()>1024*1024) {
        emit stopped("invalid_ca"); return;
    }
    const auto pem=source.read(1024*1024+1);
    if (pem.size()!=source.size() || pem.contains("PRIVATE KEY")) { emit stopped("invalid_ca"); return; }
    const auto roots = QSslCertificate::fromData(pem,QSsl::Pem);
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
    probe::point("client.connect");
    phase = 1;
    protocol = {};
    timer.start(5000);
    socket.connectToHostEncrypted(host,port);
}
void Messenger::loginAccount(QString host, quint16 port, QString ca, QString name, QString user,
                             QString password, bool create) {
    if (phase) return;
    reconnect.stop(); attempts=0; ticket.clear(); closing=false; waiting=false; switching=false;
    this->host=host; this->port=port; this->ca=ca; loginName=user;
    credentials = {{"username",user},{"password",password},{"mode",create ? "register" : "login"}};
    login(host,port,ca,name.isEmpty() ? user : name);
    if (!phase) credentials = {};
}
void Messenger::recoverAccount(QString host,quint16 port,QString ca,QString user,QString password,QString code) {
    if (phase) return;
    reconnect.stop(); attempts=0; ticket.clear(); closing=false; waiting=false; switching=false;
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
bool Messenger::blobRequest(QString type,QJsonObject fields) {
    const auto id=fields.value("id").toString();
    const auto request=token(QUuid::createUuid());
    fields.insert("req",request);
    if (!blobsReady || !accountSession || phase!=4 || !blobId.isEmpty() || QUuid(id).isNull() ||
        !type.startsWith("blob_") || !write(type,fields)) return false;
    blobId=id;
    blobRequestId=request;
    blobDeadline=QDeadlineTimer(15000);
    return true;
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

void Messenger::publishGroups() {
    if (!groups) return;
    QJsonArray rows;
    for (const auto &value : groups->rooms()) {
        auto row=value.toObject();
        const auto state=groups->state(QUuid(row.value("room").toString()));
        const auto members=state->members();
        const bool blocked=groupBlocked.contains(row.value("room").toString());
        bool available=row.value("joined").toBool() && members.size()>1 && !blocked;
        QJsonArray list;
        for (const auto &value : row.value("members").toArray()) {
            auto person=value.toObject();
            const auto account=person.value("account").toString();
            const auto member=members.value(QUuid(account));
            const bool verified=groupPin(member);
            available &= verified;
            const auto profile=people.value(account);
            person.insert("trust",verified ? QStringLiteral("verified") :
                          conflicts.contains(account) || profile.value("generation").toInteger()>member.generation ?
                          QStringLiteral("changed") : QStringLiteral("unverified"));
            person.insert("name",account==address() ? loginName : profile.value("name").toString());
            person.insert("avatar",profile.value("avatar"));
            list.append(person);
        }
        row.insert("members",list);
        row.insert("canSend",available);
        row.insert("blocked",blocked);
        rows.append(row);
    }
    emit groupsChanged(rows);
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
    if (phase!=4 || !groups || !groups->ready() || groupBlocked.contains(room)) {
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
    if (!groupQuery.id.isEmpty() || !inviteDelay.hasExpired()) {
        if (action=="create" || groupIntent) return emit notice("group_unavailable");
        groupIntent=Intent{room,action,target,name,avatar};
        return;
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
    inviteDelay=QDeadlineTimer(260);
}

QStringList Messenger::invitees() {
    QStringList list;
    if (phase!=4 || !groupsReady()) return list;
    for (auto it=people.cbegin();it!=people.cend();++it) {
        const auto &row=it.value();
        const GroupMember member{QUuid(it.key()),row.value("device").toInt(),
                                 row.value("generation").toInteger(),unpack(row.value("key"))};
        if (member.valid() && groupPin(member)) list.append(it.key());
    }
    return list;
}

void Messenger::groupCreate(const QString &name,const QString &avatar,const QStringList &targets) {
    if (targets.size()>19 || !invitations.isEmpty() || !groupQuery.id.isEmpty()) return emit notice("group_unavailable");
    for (const auto &account : targets) {
        const auto row=people.value(account);
        if (!groupPin({QUuid(account),row.value("device").toInt(),row.value("generation").toInteger(),
                       unpack(row.value("key"))}))
            return emit notice("group_identity_unverified");
    }
    createdRoom.clear();
    groupAction({},"create",{},name,avatar);
    if (groupQuery.type=="group_event") invitations=targets;
}

void Messenger::groupFrame(const Message &message) {
    const auto &fields=message.fields;
    if (!groups) return;
    if (message.type=="group_changed") {
        syncGroup(fields.value("room").toString());
        return;
    }
    if (message.type=="group_cipher") return groupIncoming(message,true);
    const auto id=fields.value("id").toString();
    const auto flight=flights.value(id);
    if (probe::sink && (message.type=="group_bundle" || message.type=="group_ack"))
        probe::point(flight.type.isEmpty() ? "client.late" : "client.reply",flight.group,QUuid(id),QUuid(flight.peer),flights.size());
    if (message.type=="group_bundle" && (flight.type=="group_claim" || flight.type=="late_claim") &&
        fields.value("from")==flight.peer) {
        flights.remove(id);
        for (const auto &value : history->groupPending()) {
            const auto row=value.toObject();
            if (row.value("id")!=id) continue;
            const auto target=GroupMember::decode(row.value("target").toArray());
            if (QDateTime::currentMSecsSinceEpoch()-row.value("time").toInteger()>=Spool::lifetime*1000LL) {
                groupTransfer(row,true);
                return;
            }
            const auto current=groups->state(flight.group.room);
            if (!target || !current || current->epoch()!=flight.group.epoch || current->head()!=flight.group.head ||
                current->members().value(target->account)!=*target || token(target->account)!=flight.peer ||
                groupBlocked.contains(token(flight.group.room)) || !groupPin(*target) ||
                row.value("group").toArray()!=flight.group.encode() || fields.value("group")!=flight.group.encode() ||
                fields.value("generation")!=target->generation ||
                (!device.session(endpoint(flight.peer)) &&
                 !device.establish(endpoint(flight.peer),unpack(fields.value("material"))).ok())) {
                emit notice("group_session_failed");
                return;
            }
            groupTransfer(row,true);
            break;
        }
        return;
    }
    if (message.type=="group_ack" || message.type=="group_status") {
        if (flight.type.isEmpty() || fields.value("to")!=flight.peer) return;
        const auto state=fields.value("state").toString();
        if (message.type=="group_ack" && (state=="stored" || state=="queued") && flight.type=="read") {
            flights.remove(id);
            if (!device.retireRead(id)) emit notice("receipt_pending");
        } else if (message.type=="group_ack" && (state=="stored" || state=="queued") && flight.type=="receipt") {
            flights.remove(id);
            if (!write("consume",{{"from",flight.peer},{"id",flight.original}})) emit notice("receipt_pending");
        } else if (flight.type!="receipt" && (state=="queued" || state=="stored")) {
            flights.remove(id);
            if (history->groupProgress(flight.group,id,flight.peer,1))
                emit groupHistoryChanged(token(flight.group.room),token(flight.group.message));
        } else if (flight.type!="receipt" && flight.type!="read" && state!="unknown") groupTerminal(id,state);
        else flights.remove(id);
        return;
    }
    if (!groups || groupQuery.id.isEmpty() || fields.value("id")!=groupQuery.id) return;
    auto request=std::exchange(groupQuery,{});
    const auto invalid=[&] {
        groupQueue.clear();
        if (!request.room.isEmpty()) groupBlocked.insert(request.room);
        publishGroups();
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
        publishGroups();
        nextGroup();
        return;
    }
    if (fields.value("room")!=request.room) return invalid();
    if (message.type=="group_saved" && request.type=="group_event" && fields.value("epoch")==request.upto) {
        if (request.upto==1) {
            if (!invitations.isEmpty()) createdRoom=request.room;
            emit groupSaved(request.room);
        }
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
        if (outcome==GroupBook::Outcome::Saved) groupBlocked.remove(request.room);
        else if (outcome==GroupBook::Outcome::Rejected) {
            groupBlocked.insert(request.room);
            emit notice("group_identity_or_history_conflict");
        } else if (outcome==GroupBook::Outcome::Storage) {
            groupBlocked.insert(request.room);
            emit notice("group_storage_unavailable");
        }
    }
    publishGroups();
    auto held=std::exchange(groupHeld,{});
    for (const auto &row : held) {
        if (row.fields.value("group").toArray().at(1)==request.room) groupIncoming(row,false);
        else groupHeld.append(row);
    }
    groupResume();
    nextGroup();
}

QJsonObject Messenger::pendingMessages() const {
    auto rows=device.pending();
    for (const auto &id : rows.keys()) {
        if (device.isRead(id) || rows.value(id).toObject().contains("group")) rows.remove(id);
    }
    return rows;
}

QVariantMap Messenger::groupHistory(const QString &room,qint64 before,const QString &search,const QString &sent) {
    return history ? history->groupPage(room,before,search,sent) : QVariantMap{{"error",true}};
}

void Messenger::groupSeen(const QString &room) {
    if (!groups || !history || phase!=4 || groupBlocked.contains(room) || !flushGroups()) return;
    for (const auto &value : history->groupUnread(room)) {
        const auto row=value.toObject();
        const auto group=Device::Group::decode(row.value("group").toArray());
        if (!group || token(group->room)!=room) return emit notice("group_history_unavailable");
        const auto version=groups->at(group->room,group->epoch,groupLocal.account);
        const auto from=row.value("sender").toString(), id=row.value("id").toString();
        const auto member=version ? version->members().value(QUuid(from)) : GroupMember{};
        const auto current=groups->state(group->room);
        if (member.valid() && current && current->members().value(member.account)==member &&
            current->members().value(groupLocal.account)==groupLocal) {
            if (!groupPin(member) || device.markGroupRead(endpoint(from),QUuid(id),*group).isNull())
                return emit notice("read_pending");
        }
        probe::point("history.seen",*group,QUuid(id),QUuid(from));
        if (!history->groupSeen(room,from,id)) return emit notice("group_history_unavailable");
    }
    groupReads();
    emit groupSummaryChanged(history->groupSummary());
}

void Messenger::groupSettings(const QString &room,bool pinned,bool muted) {
    if (history && history->groupSettings(room,pinned,muted)) emit groupSummaryChanged(history->groupSummary());
}

bool Messenger::groupClear(const QString &room) {
    if (!history || !flushGroups() || !history->groupClear(room)) return false;
    emit groupHistoryChanged(room);
    emit groupSummaryChanged(history->groupSummary());
    return true;
}

std::optional<Messenger::BlobGroup> Messenger::groupAttachment(const QString &room) {
    const auto state=groups ? groups->state(QUuid(room)) : nullptr;
    if (!blobsReady || phase!=4 || !state || state->closed() || token(state->group())!=room ||
        groupBlocked.contains(room)) return {};
    auto people=state->members();
    if (people.take(groupLocal.account)!=groupLocal || people.isEmpty()) return {};
    QJsonArray peers;
    for (const auto &member : std::as_const(people)) {
        if (!groupPin(member)) return {};
        peers.append(token(member.account));
    }
    return BlobGroup{{state->group(),QUuid::createUuid(),state->epoch(),state->head()},peers};
}

QString Messenger::resendGroup(const QString &room,qint64 version,const QString &text,const QString &reply) {
    // 在发送线程复查确认时的群版本。
    const auto state=groups ? groups->state(QUuid(room)) : nullptr;
    if (!state || version<=0 || state->epoch()!=version) {
        emit notice("group_epoch_mismatch");
        return {};
    }
    return sendGroup(room,text,reply);
}

QString Messenger::sendGroup(const QString &room,const QString &text,const QString &reply,const Device::Group *expected) {
    const auto state=groups ? groups->state(QUuid(room)) : nullptr;
    if (phase!=4 || !history || !state || state->closed() || token(state->group())!=room || groupBlocked.contains(room) ||
        text.isEmpty() || text.toUtf8().size()>8192) { emit notice("group_unavailable"); return {}; }
    if (expected && (!expected->valid() || state->group()!=expected->room ||
                     state->epoch()!=expected->epoch || state->head()!=expected->head)) {
        emit notice("group_epoch_mismatch");
        return {};
    }
    auto people=state->members();
    if (people.take(groupLocal.account)!=groupLocal || people.isEmpty()) { emit notice("group_unavailable"); return {}; }
    QJsonArray targets;
    for (const auto &target : std::as_const(people)) {
        if (!groupPin(target)) { emit notice("group_identity_unverified"); return {}; }
        targets.append(QJsonArray{token(QUuid::createUuid()),target.encode()});
    }
    const Device::Group group=expected ? *expected :
        Device::Group{state->group(),QUuid::createUuid(),state->epoch(),state->head()};
    if (probe::sink) {
        probe::point("client.create",group,{},{},targets.size());
        for (const auto &item : targets) {
            const auto row=item.toArray();
            probe::point("client.target",group,QUuid(row.at(0).toString()),GroupMember::decode(row.at(1).toArray())->account);
        }
    }
    const auto draft=flushGroups() ? history->groupCreate(group,text,reply,targets) : History::Draft::Failed;
    if (draft!=History::Draft::Saved) {
        emit notice(draft==History::Draft::Full ? "group_queue_full" : "group_history_unavailable");
        return {};
    }
    emit groupHistoryChanged(room);
    groupResume();
    return token(group.message);
}

bool Messenger::groupWrite(const QString &type,const GroupMember &target,const QString &id,const Device::Group &group,
                            QJsonObject fields) {
    fields.insert("id",id);
    fields.insert("to",token(target.account));
    fields.insert("generation",target.generation);
    fields.insert("group",group.encode());
    const bool sent=write(type,fields);
    if (probe::sink) probe::point(sent ? (type=="group_claim" ? "client.claim" : "client.submit") :
                                 "client.write_error",group,QUuid(id),target.account,flights.size());
    return sent;
}

bool Messenger::groupTransfer(const QJsonObject &row,bool retry) {
    const auto group=Device::Group::decode(row.value("group").toArray());
    const auto target=GroupMember::decode(row.value("target").toArray());
    const auto id=row.value("id").toString();
    if (flights.value(id).type=="late_claim" && (retry ||
        QDateTime::currentMSecsSinceEpoch()-row.value("time").toInteger()>=Spool::lifetime*1000LL))
        flights.remove(id);
    if (!group || !target || phase!=4 || flights.size()>=128 || flights.contains(id)) return false;
    const auto state=groups->state(group->room);
    if (!state || state->epoch()<group->epoch || !people.contains(token(target->account))) return false;
    const auto peer=token(target->account);
    const bool stored=row.value("state").toInt()==1;
    auto finish=[&](const QString &code) {
        flights.insert(id,{*group,peer,"local",{},QDeadlineTimer(5000)});
        groupTerminal(id,code);
        return false;
    };
    if (people.value(peer).value("generation").toInteger()>target->generation) return finish("device_replaced");
    if (!groupPin(*target)) return false;
    if (QDateTime::currentMSecsSinceEpoch()-row.value("time").toInteger()>=Spool::lifetime*1000LL)
        return finish("message_expired");
    const auto address=endpoint(peer);
    auto cipher=device.retryGroup(address,QUuid(id),*group);
    if (!retry && (stored || (attempted.contains(id) && !cipher.isEmpty()))) {
        if (!write("group_status",{{"id",id},{"to",peer}})) return false;
        flights.insert(id,{*group,peer,"group_status",{},QDeadlineTimer(5000)});
        return true;
    }
    if ((!retry && attempted.contains(id)) || groupBlocked.contains(token(group->room))) return false;
    if (cipher.isEmpty() && (state->epoch()!=group->epoch || state->head()!=group->head ||
                            state->members().value(groupLocal.account)!=groupLocal))
        return finish("group_epoch_mismatch");
    if (cipher.isEmpty() && !device.session(address)) {
        if (requests.contains(peer)) return false;
        for (const auto &flight : std::as_const(flights))
            if (flight.peer==peer && flight.type=="group_claim") return false;
        if (!groupWrite("group_claim",*target,id,*group)) return false;
        flights.insert(id,{*group,peer,"group_claim",{},QDeadlineTimer(5000)});
        attempted.insert(id);
        return true;
    }
    if (cipher.isEmpty()) {
        probe::point("device.encrypt",*group,QUuid(id),target->account);
        const auto sealed=device.sealGroup(address,QUuid(id),*group,row.value("body").toString().toUtf8(),
                                           row.value("reply").toString());
        if (!sealed.ok()) { emit notice("group_encrypt_failed"); return false; }
        probe::point("device.persisted",*group,QUuid(id),target->account);
        cipher=sealed.data;
    }
    if (!groupWrite("group_send",*target,id,*group,{{"cipher",pack(cipher)},{"receipt",false}})) return false;
    flights.insert(id,{*group,peer,"group_send",{},QDeadlineTimer(5000)});
    attempted.insert(id);
    return true;
}

bool Messenger::retryGroup(const QString &id) {
    if (!groups || !history) return false;
    for (const auto &value : history->groupPending())
        if (value.toObject().value("id")==id) return groupTransfer(value.toObject(),true);
    return false;
}

void Messenger::groupResume() {
    groupPoll=QDeadlineTimer(3000);
    if (!groups || !history || !flushGroups()) return;
    for (const auto &id : flights.keys()) {
        auto flight=flights.find(id);
        if (!flight->deadline.hasExpired()) continue;
        if (probe::sink) probe::point("client.expired",flight->group,QUuid(id),QUuid(flight->peer),flights.size());
        if (flight->type=="group_claim") {
            // 保留迟到响应的关联，允许按原编号手动重试。
            flight->type="late_claim";
            flight->deadline=QDeadlineTimer(Spool::lifetime*1000LL);
            emit notice("delivery_unknown");
            continue;
        }
        if (flight->type!="receipt") {
            flights.erase(flight);
            continue;
        }
        const auto room=token(flight->group.room);
        const auto state=groups->state(flight->group.room);
        const auto previous=groups->at(flight->group.room,flight->group.epoch,groupLocal.account);
        const auto peer=previous ? previous->members().value(QUuid(flight->peer)) : GroupMember{};
        if (state && (!peer.valid() || state->members().value(peer.account)!=peer ||
                      state->members().value(groupLocal.account)!=groupLocal ||
                      !groups->at(flight->group.room,flight->group.epoch,peer.account))) {
            flights.erase(flight);
            continue;
        }
        if (state && !groupBlocked.contains(room) && groupPin(peer))
            groupWrite("group_send",peer,id,flight->group,{{"cipher",pack(flight->cipher)},{"receipt",true}});
        flight->deadline=QDeadlineTimer(5000);
    }
    groupReads();
    for (const auto &value : history->groupPending()) groupTransfer(value.toObject(),false);
}

void Messenger::groupReads() {
    const auto pending=device.pending();
    for (auto it=pending.constBegin(); it!=pending.constEnd(); ++it) {
        const auto row=it.value().toObject();
        if (!row.contains("read") || !row.contains("group") || flights.contains(it.key())) continue;
        const auto group=Device::Group::decode(row.value("group").toArray());
        if (!group) continue;
        if (groupBlocked.contains(token(group->room))) continue;
        const auto state=groups->state(group->room);
        if (!state) continue;
        const auto from=row.value("to").toString().section('/',0,0);
        const auto member=state->members().value(QUuid(from));
        const auto version=groups->at(group->room,group->epoch,groupLocal.account);
        if (!version || !member.valid() || version->members().value(member.account)!=member ||
            state->members().value(groupLocal.account)!=groupLocal ||
            QDateTime::currentSecsSinceEpoch()-row.value("created").toInteger()>=Spool::lifetime) {
            if (!device.discardGroup(QUuid(it.key()))) emit notice("receipt_pending");
            continue;
        }
        if (!groupPin(member)) continue;
        const auto bytes=device.retryGroup(endpoint(from),QUuid(it.key()),*group);
        if (!bytes.isEmpty() && groupWrite("group_send",member,it.key(),*group,{{"cipher",pack(bytes)},{"receipt",true}}))
        {
            probe::point("device.read_sent",*group,QUuid(it.key()),QUuid(from));
            flights.insert(it.key(),{*group,from,"read",{},QDeadlineTimer(5000)});
        }
    }
}

void Messenger::groupTerminal(const QString &id,const QString &code) {
    if (flights.value(id).type=="receipt" && (code=="spool_storage" || code=="queue_full")) {
        flights[id].deadline=QDeadlineTimer(5000);
        return emit notice(code);
    }
    const auto flight=flights.take(id);
    const int state=code=="message_expired" ? -1 : code=="device_replaced" ? -2 :
                    code=="group_revoked" ? -3 : code=="group_epoch_mismatch" ? -4 : 0;
    if (state && flight.type=="read") device.discardGroup(QUuid(id));
    else if (state && flight.type!="receipt" && history->groupProgress(flight.group,id,flight.peer,state)) {
        if (!device.discardGroup(QUuid(id))) emit notice("group_storage_unavailable");
        emit groupHistoryChanged(token(flight.group.room),token(flight.group.message));
    }
    if (state==-4) syncGroup(token(flight.group.room));
    emit notice(code);
}

bool Messenger::flushGroups() {
    const auto rows=device.groupArchive();
    for (auto it=rows.constBegin(); it!=rows.constEnd(); ++it) {
        const auto row=it.value().toObject();
        const auto group=Device::Group::decode(row.value("group").toArray());
        const auto peer=row.value("peer").toString().section('/',0,0);
        const auto id=row.value("id").toString();
        if (!group || !history) return false;
        const auto ok=row.contains("progress") ? history->groupProgress(*group,id,peer,row.value("progress").toInt()) :
            history->groupPut(*group,peer,id,row.value("body").toString(),row.value("reply").toString());
        if (!ok) return false;
        if (probe::sink) probe::point(row.contains("progress") ? "history.progress" : "history.put",
                                     *group,QUuid(id),QUuid(peer),row.value("progress").toInt());
        if (!row.contains("progress")) emit incoming(token(group->room),peer,row.value("body").toString());
        device.forget(it.key());
        emit groupHistoryChanged(token(group->room),row.contains("progress") ? token(group->message) : QString{});
    }
    if (!rows.isEmpty()) emit groupSummaryChanged(history->groupSummary());
    return true;
}

void Messenger::groupIncoming(const Message &message,bool buffer) {
    const auto &fields=message.fields;
    const auto id=fields.value("id").toString(), from=fields.value("from").toString();
    const QUuid sender(from), serial(id);
    const auto group=Device::Group::decode(fields.value("group").toArray());
    const auto cipher=unpack(fields.value("cipher"));
    if (!groups || !history || !group || sender.isNull() || token(sender)!=from || serial.isNull() ||
        token(serial)!=id || fields.size()!=5 || !fields.value("receipt").isBool() || cipher.isEmpty()) return;
    if (groupBlocked.contains(token(group->room))) return;
    const auto state=groups->state(group->room);
    if (!state || state->epoch()<group->epoch) {
        if (buffer && groupHeld.size()<8) {
            groupHeld.append(message);
            syncGroup(token(group->room));
        }
        return;
    }
    const auto version=groups->at(group->room,group->epoch,groupLocal.account);
    const auto member=version ? version->members().value(sender) : GroupMember{};
    if (!version || version->head()!=group->head || version->members().value(groupLocal.account)!=groupLocal ||
        state->members().value(groupLocal.account)!=groupLocal || !member.valid() || !groupPin(member) ||
        !groups->at(group->room,group->epoch,sender))
        return emit notice("group_identity_or_history_conflict");
    if (!fields.value("receipt").toBool() &&
        std::count_if(flights.cbegin(),flights.cend(),[](const auto &item){return item.type=="receipt";})>=32)
        return stop("group_receipt_capacity",true);
    if (!flushGroups()) return emit notice("group_history_unavailable");
    Device::Receipt receipt;
    probe::point("device.open",*group,serial,sender);
    const auto result=device.openGroup(endpoint(from),serial,*group,cipher,receipt,fields.value("receipt").toBool(),
        [&](const QUuid &original) { return history->groupOriginal(*group,token(original),member); });
    if (!flushGroups()) return emit notice("group_history_unavailable");
    if (probe::sink) probe::point(receipt.delivered ? "device.delivered" : receipt.read ? "device.read" :
                                  receipt.cipher.isEmpty() ? "device.rejected" : "device.receipt",*group,serial,sender);
    if (receipt.delivered || receipt.read) {
        if (!write("consume",{{"from",from},{"id",id}})) emit notice("receipt_pending");
        return;
    }
    if (receipt.cipher.isEmpty()) return emit notice("group_decrypt_failed");
    const auto answer=token(receipt.id);
    const auto sent=groupWrite("group_send",member,answer,*group,{{"cipher",pack(receipt.cipher)},{"receipt",true}});
    flights.insert(answer,{*group,from,"receipt",id,QDeadlineTimer(5000),receipt.cipher});
    if (!sent) emit notice("receipt_pending");
    if (result.ok() && cipher.front()==3 && inventory<2) refresh=QDeadlineTimer(0);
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
QVariantMap Messenger::reference(const QString &peer,const QString &id,bool group) {
    if (phase!=4 || !history || !(group ? flushGroups() : flushHistory())) return {};
    return history->reference(peer,id,group);
}
bool Messenger::erase(const QString &peer,const QString &id,const QString &author,bool group) {
    if (phase!=4 || !history || !(group ? flushGroups() : flushHistory()) ||
        !device.checkpoint() || !history->erase(peer,id,author,group)) return false;
    if (group) emit groupSummaryChanged(history->groupSummary());
    else emit historyChanged(history->summary());
    return true;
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
void Messenger::network(bool available) {
    // 只有已登录且仍持有会话凭证的连接才可以恢复。
    if (closing || ticket.isEmpty()) return;
    if (!available && !waiting) {
        waiting=true;
        switching=true;
        reconnect.stop();
        if (phase) stop("network_offline",true);
    } else if (available && waiting) {
        waiting=false;
        if (!phase) {
            // 线路恢复后再关闭旧连接，避免断网时丢掉断开信号。
            socket.abort();
            reconnect.start(500<<std::min(attempts,4));
        }
    }
}
void Messenger::logout() {
    if (waiting && !phase) socket.abort();
    waiting=false;
    switching=false;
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
    uploadId.clear(); material.clear(); inventory=-1; uploads=0;
    blobsReady=false;
    const auto blob=std::exchange(blobId,{});
    if (!blob.isEmpty()) emit blobResult("error",{{"id",blob},{"code","blob_disconnected"}});
    timer.stop();
    if (!waiting || !again) socket.abort();
    for (const auto &id : pending.keys()) emit result(id,false,reliable ? "delivery_unknown" : reason);
    for (const auto &id : drafts.keys()) emit result(id,false,reliable ? "draft_not_sent" : reason);
    pending.clear(); drafts.clear(); requests.clear(); held.clear(); people.clear(); conflicts.clear();
    credentials = {};
    receipts.clear(); resumed.clear(); acknowledged.clear();
    groups.reset(); groupLocal={}; groupQuery={}; groupQueue.clear(); groupBlocked.clear(); groupIntent.reset();
    flights.clear(); attempted.clear(); groupHeld.clear();
    createdRoom.clear(); invitations.clear(); groupListed=false;
    reliable=false; accountSession=false; queueStatus=false; recoveryStock=false;
    closing=false;
    if (again) {
        if (!waiting) reconnect.start(500<<std::min(attempts,4));
        emit stopped("reconnecting");
    } else {
        waiting=false;
        switching=false;
        ticket.clear();
        emit stopped(reason);
    }
}
CryptoEngine::Endpoint Messenger::endpoint(const QString &account) const {
    return {QUuid(account),quint8(people.value(account).value("device").toInt())};
}
QByteArray Messenger::scan(const QString &account,const QString &digits) {
    if (digits.size()!=60 || number(account)!=digits) return {};
    return device.scan(endpoint(account)).data;
}
bool Messenger::compare(const QString &account,const QString &digits,const QByteArray &bytes) {
    return !bytes.isEmpty() && digits.size()==60 && number(account)==digits &&
        device.scan(endpoint(account),bytes).ok() && verify(account,digits);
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
    publishGroups();
    emit updated(); return true;
}
bool Messenger::accept(const QString &account) {
    if (!people.contains(account) || conflicts.contains(account)) return false;
    if (!device.trust(endpoint(account),unpack(people.value(account).value("key"))).ok()) return false;
    for (const auto &message : held.take(account)) frame(message);
    emit updated(); return true;
}
bool Messenger::replace(const QString &account) {
    if (phase!=4 || !conflicts.contains(account) || !people.contains(account) || !flushHistory() || !flushGroups())
        return false;
    const auto row=people.value(account);
    const auto previous=device.pending();
    if (accountSession) for (auto it=previous.begin(); it!=previous.end(); ++it) {
        const auto old=it.value().toObject();
        if (!old.value("to").toString().startsWith(account+"/")) continue;
        if (old.contains("group")) {
            if (old.contains("read")) continue;
            const auto group=Device::Group::decode(old.value("group").toArray());
            if (!history || !group || !history->groupProgress(*group,it.key(),account,-2)) return false;
            emit groupHistoryChanged(token(group->room),token(group->message));
        } else if (!terminal(account,it.key(),"device_replaced")) return false;
    }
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
QVariantMap Messenger::security() {
    const bool live=phase==4 && socket.isEncrypted();
    const bool certificate=live && socket.peerVerifyMode()==QSslSocket::VerifyPeer && !socket.peerCertificate().isNull();
    QStringList known,unknown,changed;
    QVariantList checks;
    if (live) for (auto it=people.cbegin();it!=people.cend();++it) {
        const auto &person=it.value();
        const auto name=person.value("name").toString();
        const bool conflict=conflicts.contains(it.key());
        const bool verified=!conflict && device.verified(endpoint(it.key()));
        if (conflict) changed.append(name);
        else if (verified) known.append(name);
        else unknown.append(name);
        // 不将原始身份材料交给界面。
        checks.append(QVariantMap{{"account",it.key()},{"name",name},{"username",person.value("username").toString()},
            {"avatar",person.value("avatar").toString()},{"changed",conflict},{"verified",verified}});
    }
    std::sort(checks.begin(),checks.end(),[](const QVariant &a,const QVariant &b) {
        const auto x=a.toMap(),y=b.toMap();
        if (x.value("changed")!=y.value("changed")) return x.value("changed").toBool();
        if (x.value("verified")!=y.value("verified")) return !x.value("verified").toBool();
        const auto order=x.value("name").toString().localeAwareCompare(y.value("name").toString());
        return order ? order<0 : x.value("username").toString()<y.value("username").toString();
    });
    return {{"client",CIPHERCHAT_VERSION},{"server",live ? serverVersion : QString{}},
        {"tls",live && socket.sessionProtocol()==QSsl::TlsV1_3},{"certificate",certificate},
        {"identity",device.ready() && device.identity().ok()},{"account",address()},
        {"device",device.address().device},{"archive",history && history->ready()},
        {"stock",live ? inventory : -1},{"signedAt",signedAt},{"epoch",epoch},
        {"pending",!uploadId.isEmpty()},{"failed",!uploadId.isEmpty() && uploads>=3 && timeout.isForever()},
        {"verified",known},{"unknown",unknown},{"changed",changed},{"checks",checks}};
}

void Messenger::publishKey() {
    if (uploads>=3) {
        timeout=QDeadlineTimer(QDeadlineTimer::Forever);
        emit notice("prekey_upload_failed");
        return;
    }
    timeout=QDeadlineTimer(5000 << uploads++);
    if (!write("upload",{{"bundle",pack(material)},{"id",uploadId}})) emit notice("prekey_upload_failed");
}

void Messenger::stock(const QJsonObject &fields) {
    inventory=fields.value("stock").toInt(-1);
    const auto server=fields.value("epoch").toInteger();
    if (inventory<0 || inventory>32 || server<1) return stop("invalid_inventory");
    if (!uploadId.isEmpty()) return;
    probe::point("stock.check",{},{},{},inventory);
    const auto status=device.maintain();
    probe::point("stock.checked");
    if (!status.ok()) return stop("prekey_storage");
    const auto values=QJsonDocument::fromJson(status.data).array();
    epoch=values.at(1).toInteger();
    signedAt=values.at(2).toInteger();
    if (server>epoch) return stop("prekey_epoch_conflict");
    if (server==epoch && inventory>=2) return;
    probe::point("stock.generate");
    const auto bundle=device.issue();
    probe::point("stock.generated");
    if (!bundle.ok()) return emit notice("prekey_storage");
    material=bundle.data;
    uploadId=token(QUuid::createUuid());
    uploads=0;
    publishKey();
}
void Messenger::frame(const Message &message) {
    const auto &f = message.fields;
    const auto id = f.value("id").toString(), from = f.value("from").toString();
    if (phase==4 && !blobId.isEmpty() && id==blobId && f.value("req")==blobRequestId &&
        (message.type=="error" || message.type=="blob_ack" || message.type=="blob_info" || message.type=="blob_data")) {
        blobId.clear();
        emit blobResult(message.type,f);
        return;
    }
    if (message.type == "error") {
        const auto code = f.value("code").toString();
        // 同一会话换网后，服务端可能还没收到旧连接的断开通知。
        if (phase==3 && switching && !ticket.isEmpty() && code=="identity_conflict")
            return stop(code,true);
        if (phase != 4) return stop(code);
        if (!groupQuery.id.isEmpty() && groupQuery.id==id) {
            if (groupQuery.type=="group_event" && groupQuery.upto==1) invitations.clear();
            groupQuery={};
            emit notice(code);
            nextGroup();
            return;
        }
        if (flights.contains(id)) {
            groupTerminal(id,code);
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
        auto proof = device.sign(Protocol::digest(profile,nonce,socket.peerCertificate()));
        probe::point("client.challenge");
        phase = 3;
        auto fields = credentials.value("mode")=="recover" ? credentials : std::exchange(credentials,{});
        if (fields.value("mode")=="recover" && recoveryStock) {
            if (!device.maintain().ok()) return stop("prekey_storage");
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
        blobsReady=accountSession && f.value("attachments")==true;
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
        probe::point("client.online");
        phase = 4;
        ticket=unpack(f.value("session")); attempts=0; switching=false;
        reliable=f.value("reliable").toBool();
        queueStatus=accountSession && reliable && f.value("queue_status").toBool();
        lookup=QDeadlineTimer(1000);
        if (f.value("profile").isObject()) emit signedIn(f.value("profile").toObject());
        if (history) emit historyChanged(history->summary());
        if (history && groups) emit groupSummaryChanged(history->groupSummary());
        timer.start(200);
        refresh=QDeadlineTimer(60000);
        serverVersion=f.value("server").toString().left(24);
        stock(f);
        if (phase!=4) return;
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
    if (message.type=="inventory") return stock(f);
    if (message.type=="published") {
        if (uploadId.isEmpty() || id!=uploadId) return;
        if (f.value("epoch").toInteger()!=epoch) return stop("prekey_epoch_conflict");
        uploadId.clear(); material.clear();
        return stock(f);
    }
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
        if (groups) {
            publishGroups();
            if (groupQuery.id.isEmpty() && groupQueue.isEmpty() && !groupListed) {
                groupListed=true;
                listGroups();
            }
        }
        groupResume();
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
        if (!cipher.isEmpty() && cipher.front()==3 && inventory<2) refresh=QDeadlineTimer(0);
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
