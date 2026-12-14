#include "probe.h"
#include <chrono>
#include "secure.h"
#include "accounts.h"
#include <QPointer>
#include "spool.h"
#include "timing.h"
#include "engine.h"
#include "groupledger.h"
#include "blobstore.h"

namespace {
bool write(ClientSession &s, QString type, QJsonObject fields = {}) {
    std::optional<timing::Scope> measure;
    if (type=="sealed") measure.emplace(timing::Step::Relay);
    if (Protocol::write(*s.socket, {type, fields})) return true;
    QMetaObject::invokeMethod(s.socket,&QSslSocket::abort,Qt::QueuedConnection);
    return false;
}
QUuid uuid(const QJsonValue &value) {
    const QUuid id(value.toString());
    return id.toString(QUuid::WithoutBraces) == value.toString() ? id : QUuid{};
}
QByteArray decode(const QJsonValue &v) {
    return QByteArray::fromBase64(v.toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
}
QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
GroupMember binding(const QJsonObject &profile) {
    return {uuid(profile.value("account")),profile.value("device").toInt(),profile.value("generation").toInteger(),
            decode(profile.value("key"))};
}
}

QByteArray SecureRouter::digest(const QJsonObject &profile, const QByteArray &nonce, const QSslCertificate &cert) {
    QJsonArray transcript{"cipherchat/login/1", profile, QString::fromLatin1(nonce.toHex()),
                          QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex())};
    return QCryptographicHash::hash(QJsonDocument(transcript).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
}

void SecureRouter::publish() {
    if (accounts) {
        for (auto *s : devices.values()) {
            const auto owner=QUuid(entries.value(s).profile.value("account").toString());
            const auto list=accounts->relations(owner);
            QJsonArray roster;
            for (const auto &value : list.value("friends").toArray()) {
                const auto id=value.toObject().value("account").toString();
                auto row=accounts->profile(QUuid(id));
                if (row.isEmpty()) continue;
                auto *online=devices.value(id);
                row.insert("online",online && entries.value(online).listed);
                roster.append(row);
            }
            if (write(*s,"roster",{{"devices",roster}}))
                write(*s,"social",{{"requests",list.value("requests")},{"blocks",list.value("blocks")}});
        }
        return;
    }
    QJsonArray roster;
    for (const auto &e : std::as_const(entries)) if (e.listed) roster.append(e.profile);
    for (auto *s : devices.values()) write(*s,"roster",{{"devices",roster}});
}
void SecureRouter::remove(ClientSession &s) {
    const auto entry = entries.take(&s);
    if (entry.online) {
        devices.remove(entry.profile.value("account").toString());
        publish();
    }
}

void SecureRouter::dispatch(ClientSession &s) {
    if (!spool || !accounts) return;
    auto &entry=entries[&s];
    const QUuid owner(entry.profile.value("account").toString());
    if (owner.isNull() || entry.offered.size()>=8) return;
    const auto now=QDateTime::currentSecsSinceEpoch();
    for (const auto &row : spool->fetch(owner,now)) {
        if (entry.offered.size()>=8) return;
        const QPair pair(row.from,row.id);
        if (entry.offered.contains(pair)) continue;
        QJsonObject fields{{"from",token(row.from)},{"id",token(row.id)},
                           {"cipher",QString::fromLatin1(row.cipher.toBase64())}};
        if (!row.route.isEmpty()) {
            const auto group=Device::Group::decode(row.route.value("group").toArray());
            const auto from=GroupMember::decode(row.route.value("sender").toArray());
            const auto to=GroupMember::decode(row.route.value("target").toArray());
            const auto receipt=row.route.value("receipt").toBool();
            const auto issue=group && from && to && groups && from->account==row.from &&
                *to==binding(entry.profile) && *to==binding(accounts->profile(owner)) ?
                groups->authorize(*group,*from,*to,true,receipt) : QStringLiteral("group_forbidden");
            if (!issue.isEmpty()) {
                if (issue=="group_forbidden") spool->retireGroup(owner,row.from,row.id,now);
                continue;
            }
            fields.insert("group",group->encode());
            fields.insert("receipt",receipt);
            if (!write(s,"group_cipher",fields)) return;
            probe::point("server.forward",*group,row.id,owner,entry.offered.size());
        } else if (!accounts->friends(owner,row.from)) continue;
        else if (!write(s,"sealed",fields)) return;
        entry.offered.insert(pair);
    }
}

bool SecureRouter::sweep(qint64 now) {
    if (!spool || !accounts || !spool->expire(now)) return false;
    const bool clean=!blobs || blobs->sweep(now);
    for (auto it=entries.begin(); it!=entries.end(); ++it) {
        auto &entry=it.value();
        if (!entry.online || entry.closing) continue;
        const QUuid owner(entry.profile.value("account").toString());
        entry.offered.removeIf([&](const auto &row) {
            const auto state=spool->status(row.first,owner,row.second);
            return state.error.isEmpty() && state.value!="queued";
        });
        entry.watched.removeIf([&](const auto &row) {
            if (!accounts->friends(owner,row.first)) return true;
            const auto state=spool->status(owner,row.first,row.second);
            if (!state.error.isEmpty() || state.value=="queued") return false;
            if (state.value!="unknown") write(*it.key(),"message_state",
                {{"to",token(row.first)},{"id",token(row.second)},{"state",state.value}});
            return true;
        });
        dispatch(*it.key());
    }
    return clean;
}

bool SecureRouter::admit(const QString &user) {
    while (!attempts.isEmpty() && attempts.first().hasExpired()) attempts.removeFirst();
    if (attempts.size() >= 6) return false;
    for (auto it = failures.begin(); it != failures.end();) {
        auto &window = it.value();
        while (!window.isEmpty() && window.first().hasExpired()) window.removeFirst();
        if (window.isEmpty()) it = failures.erase(it);
        else ++it;
    }
    auto &window = failures[user.left(24).toLower()];
    if (window.size() >= 5) return false;
    attempts.append(QDeadlineTimer(1000));
    window.append(QDeadlineTimer(30000));
    return true;
}

void SecureRouter::welcome(ClientSession &s,QByteArray ticket) {
    auto &entry=entries[&s];
    const auto profile=entry.profile;
    const auto account=profile.value("account").toString();
    const auto key=decode(profile.value("key"));
    auto error=[&](QString reason){write(s,"error",{{"code",reason},{"id",QString{}}});};
    if (accounts) {
        entry.profile=accounts->profile(QUuid(account));
        if (entry.profile.isEmpty()) return error("account_storage");
    }
    if (devices.contains(account) || !directory.bind(QUuid(account),profile.value("device").toInt(),key))
        return error("identity_conflict");
    if (accounts && ticket.isEmpty()) {
        ticket=accounts->session(QUuid(account));
        if (ticket.isEmpty()) return error("account_storage");
    }
    devices.insert(account,&s);
    s.name = entry.profile.value("name").toString();
    entry.online = true;
    s.deadline.stop();
    const auto stock = directory.available(QUuid(account));
    entry.listed = stock > 0;
    QJsonObject welcome{{"server",CIPHERCHAT_VERSION},{"stock",stock},{"epoch",directory.generation(QUuid(account))}};
    if (accounts) welcome.insert("profile",entry.profile);
    if (!ticket.isEmpty()) welcome.insert("session",QString::fromLatin1(ticket.toBase64()));
    if (spool) {
        welcome.insert("reliable",true);
        if (accounts) welcome.insert("queue_status",true);
    }
    if (groups) welcome.insert("groups",true);
    if (blobs) welcome.insert("attachments",true);
    if (write(s,"welcome",welcome)) {
        emit s.authenticated();
        if (entry.listed || accounts) publish();
        dispatch(s);
    }
}

void SecureRouter::route(ClientSession &s, const Message &msg) {
    const auto &f = msg.fields;
    const auto id = f.value("id").toString();
    auto error = [&](QString reason) { write(s,"error",{{"code",reason},{"id",id.left(36)}}); };
    auto &entry = entries[&s];
    if (entry.closing || entry.checking) return;
    if (!entry.online) {
        if (msg.type == "hello" && entry.challenge.isEmpty()) {
            static const QRegularExpression nick(QStringLiteral("^[\\p{L}\\p{N}_-]{1,24}\\z"));
            if (f.size() != 4 || uuid(f.value("account")).isNull() || !nick.match(f.value("name").toString()).hasMatch() ||
                f.value("device").toInt() < 1 || f.value("device").toInt() > 127 || decode(f.value("key")).size() != 33)
                return error("invalid_login");
            entry.profile = f;
            std::array<quint32,8> random;
            QRandomGenerator::system()->fillRange(random.data(),random.size());
            QByteArray nonce(reinterpret_cast<const char *>(random.data()),sizeof(random));
            entry.challenge = digest(f,nonce,s.socket->localCertificate());
            write(s,"challenge",{{"nonce",QString::fromLatin1(nonce.toBase64())}});
            return;
        }
        const auto mode=f.value("mode").toString();
        const bool materials=f.contains("bundles");
        if (msg.type != "proof" || entry.challenge.isEmpty() ||
            f.size() != (accounts ? (mode=="recover" ? (materials ? 6 : 5) : 4) : 1))
            return error("authentication_required");
        const auto profile = entry.profile;
        const auto key = decode(profile.value("key"));
        if (!CryptoEngine::verify(key,std::exchange(entry.challenge,{}),decode(f.value("signature")))) return error("invalid_proof");
        const auto account = profile.value("account").toString(), name = profile.value("name").toString();
        QByteArray ticket;
        if (accounts) {
            const auto user = f.value("username").toString();
            if (mode=="resume") {
                ticket=decode(f.value("session"));
                if (!accounts->resume(QUuid(account),profile.value("device").toInt(),key,ticket))
                    return error("invalid_session");
            } else if (mode=="recover") {
                if (!admit(user)) return error("login_rate_limited");
                const auto code=decode(f.value("recovery"));
                const auto target=accounts->recoveryAccount(user,f.value("password").toString().toUtf8(),code);
                if (target.isNull()) return error("invalid_recovery");
                if (devices.contains(token(target))) return error("identity_conflict");
                if (!materials) {
                    write(s,"recover_account",{{"account",token(target)}});
                    return;
                }
                if (token(target)!=account || !f.value("bundles").isArray()) return error("invalid_recovery");
                const auto list=f.value("bundles").toArray();
                if (list.size()!=2) return error("invalid_bundle");
                const auto issue=accounts->replace(target,profile.value("device").toInt(),key,code,
                                                   {decode(list[0]),decode(list[1])});
                if (!issue.isEmpty()) return error(issue);
                failures.remove(user.toLower());
            } else {
                if (mode != "register" && mode != "login") return error("authentication_required");
                if (!admit(user)) return error("login_rate_limited");
                const bool create=mode=="register";
                auto password=f.value("password").toString().toUtf8();
                if (password.size()<12 || password.size()>256)
                    return error(create ? "invalid_registration" : "invalid_credentials");
                if (checking>=6) return error("login_rate_limited");
                const auto digest=create ? QByteArray{} : accounts->credential(user);
                if (!create && digest.isEmpty()) return error("account_storage");
                const QPointer<ClientSession> client(&s);
                ++checking;
                entry.checking=true;
                using namespace std::chrono;
                const auto queued=steady_clock::now();
                const auto request=probe::sink ? QUuid::createUuid() : QUuid{};
                probe::point("auth.inflight",{},request,{},checking);
                pool.start([this,queued,request,client,profile,digest,user,create,password=std::move(password)]() mutable {
                    const auto started=steady_clock::now();
                    const auto result=Accounts::compute(digest,std::move(password),create);
                    const auto done=steady_clock::now();
                    QMetaObject::invokeMethod(&callback,[this,client,profile,user,create,result,queued,started,done,request] {
                        probe::point("auth.queue_us",{},request,{},duration_cast<microseconds>(started-queued).count());
                        probe::point("auth.hash_us",{},request,{},duration_cast<microseconds>(done-started).count());
                        probe::point("auth.dispatch_us",{},request,{},duration_cast<microseconds>(steady_clock::now()-done).count());
                        --checking;
                        if (!client || !entries.contains(client.data())) return;
                        auto &row=entries[client.data()];
                        if (!row.checking || row.closing || row.online || row.profile!=profile ||
                            !client->deadline.isActive() || !client->socket->isEncrypted()) return;
                        row.checking=false;
                        const auto issue=accounts->finish(uuid(profile.value("account")),profile.value("device").toInt(),
                            decode(profile.value("key")),user,profile.value("name").toString(),result,create);
                        if (!issue.isEmpty()) {
                            write(*client,"error",{{"code",issue},{"id",QString{}}});
                            return;
                        }
                        failures.remove(user.toLower());
                        welcome(*client,{});
                    },Qt::QueuedConnection);
                });
                return;
            }
        } else {
            for (const auto &e : std::as_const(entries))
                if (e.online && e.profile.value("name")==name) return error("duplicate_name");
        }
        welcome(s,ticket);
        return;
    }
    const QUuid owner(entry.profile.value("account").toString());
    if (blobs && accounts && msg.type.startsWith("blob_")) {
        const auto actor=binding(entry.profile);
        if (!actor.valid() || actor!=binding(accounts->profile(owner))) {
            write(s,"error",{{"code","blob_unavailable"},{"id",id.left(36)},{"req",f.value("req").toString().left(36)}});
            return;
        }
        return attachment(s,msg,actor);
    }
    if (groups && accounts && msg.type.startsWith("group_")) {
        const auto actor = binding(entry.profile);
        if (!actor.valid() || actor != binding(accounts->profile(owner))) return error("group_forbidden");
        if (spool && (msg.type=="group_claim" || msg.type=="group_send")) {
            const bool claim=msg.type=="group_claim";
            const auto group=Device::Group::decode(f.value("group").toArray());
            const auto to=uuid(f.value("to")), serial=uuid(f.value("id"));
            const auto generation=f.value("generation").toInteger();
            const auto peer=binding(accounts->profile(to));
            if (!group || to.isNull() || to==owner || serial.isNull() || f.size()!=(claim ? 4 : 6) ||
                (!claim && !f.value("receipt").isBool())) return error("invalid_group_request");
            if (!peer.valid() || peer.generation!=generation) return error("group_forbidden");
            const auto target=devices.value(token(to));
            if (claim) {
                const auto issue=groups->authorize(*group,actor,peer,false,false);
                if (!issue.isEmpty()) return error(issue);
                if (target && !entries.value(target).listed) return error("prekey_not_ready");
                const auto bundle=directory.claim(to,owner,serial,peer.key);
                if (!bundle.error.isEmpty()) return error(bundle.error);
                if (target) write(*target,"inventory",{{"stock",directory.available(to)},{"epoch",directory.generation(to)}});
                write(s,"group_bundle",{{"id",id},{"from",token(to)},{"group",group->encode()},
                      {"material",QString::fromLatin1(bundle.data.toBase64())},{"generation",generation}});
                return;
            }
            const auto bytes=decode(f.value("cipher"));
            if (bytes.size()<2 || bytes.size()>45000 || (bytes.front()!=2 && bytes.front()!=3))
                return error("invalid_envelope");
            const bool receipt=f.value("receipt").toBool();
            const QJsonObject route{{"group",group->encode()},{"sender",actor.encode()},
                                    {"target",peer.encode()},{"receipt",receipt}};
            probe::point("server.receive",*group,serial,to,receipt);
            const auto issue=spool->saveGroup(owner,to,serial,bytes,QDateTime::currentSecsSinceEpoch(),route,
                [&](const QSqlDatabase &db) { return groups->authorize(*group,actor,peer,false,receipt,db); });
            if (!issue.isEmpty()) return error(issue);
            probe::point("spool.saved",*group,serial,to);
            write(s,"group_ack",{{"id",id},{"to",token(to)},{"state",target ? "stored" : "queued"}});
            if (target) dispatch(*target);
            return;
        }
        if (spool && msg.type=="group_status" && f.size()==2 && !uuid(f.value("id")).isNull()) {
            const auto to=uuid(f.value("to"));
            if (to.isNull()) return error("invalid_group_request");
            const auto state=spool->status(owner,to,uuid(f.value("id")));
            if (!state.error.isEmpty()) return error(state.error);
            write(s,"group_status",{{"id",id},{"to",token(to)},{"state",state.value}});
            return;
        }
        if (msg.type=="group_list" && f.size()==1 && !uuid(f.value("id")).isNull()) {
            const auto found = groups->list(actor);
            if (!found.error.isEmpty()) return error(found.error);
            write(s,"group_list",{{"id",id},{"rooms",found.rows}});
            return;
        }
        if (msg.type=="group_page" && f.size()==3 && !uuid(f.value("id")).isNull()) {
            const auto group = uuid(f.value("room"));
            const auto page = groups->page(actor,group,f.value("after").toInteger(-1));
            if (!page.error.isEmpty()) return error(page.error);
            write(s,"group_page",{{"id",id},{"room",token(group)},{"events",page.rows},{"upto",page.upto}});
            return;
        }
        if (msg.type!="group_event" || f.size()!=2 || uuid(f.value("id")).isNull())
            return error("invalid_group_request");
        if (!entry.groupWrite.hasExpired()) return error("group_rate_limited");
        entry.groupWrite=QDeadlineTimer(250);
        const auto event = GroupEvent::decode(f.value("event").toArray());
        if (!event) return error("invalid_group_event");
        if (event->actor!=actor) return error("group_forbidden");
        if (event->action=="invite" && !accounts->friends(owner,event->target.account))
            return error("group_forbidden");
        if ((event->action=="invite" || event->action=="replace") &&
            event->target!=binding(accounts->profile(event->target.account))) return error("group_forbidden");
        const auto issue = groups->append(*event,[&](const GroupMember &member) {
            return member==binding(accounts->profile(member.account));
        });
        if (!issue.isEmpty()) return error(issue);
        write(s,"group_saved",{{"id",id},{"room",token(event->group)},{"epoch",event->epoch}});
        if (spool) for (auto *client : devices.values()) {
            if (client==&s) continue;
            const auto page=groups->page(binding(entries.value(client).profile),event->group,event->epoch);
            if (page.error.isEmpty() && page.upto==event->epoch)
                write(*client,"group_changed",{{"room",token(event->group)}});
        }
        return;
    }
    if (accounts && msg.type=="logout" && f.isEmpty()) {
        entry.closing=true;
        const bool revoked=accounts->revoke(owner);
        write(s,"logged_out",{{"revoked",revoked}});
        s.socket->disconnectFromHost();
        return;
    }
    if (spool && msg.type=="pull" && f.size()==1) {
        const auto from=uuid(f.value("from"));
        if (from.isNull() || !accounts || !accounts->friends(owner,from)) return error("contact_required");
        if (!entry.pull.hasExpired()) return error("pull_rate_limited");
        entry.pull=QDeadlineTimer(1000);
        entry.offered.removeIf([&](const auto &row){ return row.first==from; });
        dispatch(s);
        return;
    }
    if (spool && accounts && msg.type=="message_status") {
        const auto rows=f.value("messages").toArray();
        if (f.size()!=1 || rows.isEmpty() || rows.size()>128) return error("invalid_status_request");
        if (!entry.lookup.hasExpired()) return error("status_rate_limited");
        entry.lookup=QDeadlineTimer(1000);
        if (!spool->expire(QDateTime::currentSecsSinceEpoch())) return error("spool_storage");
        entry.watched.clear();
        for (const auto &value : rows) {
            const auto row=value.toObject();
            const auto peer=uuid(row.value("to")), serial=uuid(row.value("id"));
            if (row.size()!=2 || peer.isNull() || serial.isNull()) return error("invalid_status_request");
            if (!accounts->friends(owner,peer)) continue;
            const auto state=spool->status(owner,peer,serial);
            if (!state.error.isEmpty()) return error(state.error);
            if (state.value=="queued") entry.watched.insert({peer,serial});
            if (state.value!="unknown") write(s,"message_state",
                {{"to",token(peer)},{"id",token(serial)},{"state",state.value}});
        }
        return;
    }
    if (spool && msg.type=="consume" && f.size()==2) {
        const auto from=uuid(f.value("from")), serial=uuid(f.value("id"));
        if (!entry.offered.contains({from,serial})) return error("invalid_consume");
        if (!spool->consume(owner,from,serial)) return error("spool_storage");
        entry.offered.remove({from,serial});
        dispatch(s);
        return;
    }
    if (accounts && msg.type == "search" && f.size() == 1) {
        write(s,"search_result",{{"match",accounts->search(owner,f.value("username").toString())}});
        return;
    }
    if (accounts && msg.type == "contact" && f.size() == 2) {
        const auto issue=accounts->relate(owner,uuid(f.value("to")),f.value("action").toString());
        if (!issue.isEmpty()) return error(issue);
        if (write(s,"account_result",{{"code","contact_updated"}})) publish();
        return;
    }
    if (accounts && msg.type == "profile" && f.size() == 3) {
        const auto issue=accounts->update(owner,f.value("name").toString(),f.value("avatar").toString(),f.value("bio").toString());
        if (!issue.isEmpty()) return error(issue);
        entry.profile=accounts->profile(owner);
        s.name=entry.profile.value("name").toString();
        if (write(s,"profile_result",{{"profile",entry.profile}})) publish();
        return;
    }
    if (accounts && msg.type == "password" && f.size() == 2) {
        const auto user = entry.profile.value("username").toString();
        if (!admit(user)) return error("login_rate_limited");
        const auto issue = accounts->change(owner,f.value("previous").toString().toUtf8(),f.value("password").toString().toUtf8());
        if (!issue.isEmpty()) return error(issue);
        failures.remove(user);
        const auto ticket=accounts->session(owner);
        write(s,"account_result",{{"code","password_changed"},{"session",QString::fromLatin1(ticket.toBase64())}});
        return;
    }
    if (msg.type=="inventory" && f.isEmpty()) {
        write(s,"inventory",{{"stock",directory.available(owner)},{"epoch",directory.generation(owner)}});
        return;
    }
    if (msg.type=="upload" && f.contains("bundle") &&
        (f.size()==1 || (f.size()==2 && !uuid(f.value("id")).isNull()))) {
        const auto material=decode(f.value("bundle"));
        const auto identity=decode(entry.profile.value("key"));
        const auto issue=directory.contains(owner,identity,material) ? QString{} :
            directory.upload(owner,identity,material);
        if (!issue.isEmpty()) return error(issue);
        if (!entry.listed) {
            entry.listed = true;
            publish();
        }
        write(s,"published",{{"id",id},{"stock",directory.available(owner)},{"epoch",directory.generation(owner)}});
        return;
    }
    const auto to = uuid(f.value("to")), serial = uuid(f.value("id"));
    if (to.isNull() || serial.isNull() || to == owner) return error("invalid_envelope");
    if (accounts && !accounts->friends(owner,to)) return error("contact_required");
    const auto target = devices.value(token(to));
    if (!target && !spool) return error("offline");
    const int version = accounts ? 1 : 0;
    const bool claim = msg.type == "claim" && f.size() == 2+version;
    const auto bytes = decode(f.value("cipher"));
    const bool sealed = msg.type == "sealed" && f.size() == 3+version && bytes.size() >= 2 && bytes.size() <= 45000 &&
                        (bytes.front() == 2 || bytes.front() == 3);
    if (!claim && !sealed) return error("invalid_envelope");
    QByteArray expected;
    const auto generation=f.value("generation").toInteger();
    if (accounts) {
        const auto profile=accounts->profile(to);
        if (profile.isEmpty()) return error("prekey_storage");
        if (generation < 1 || generation != profile.value("generation").toInteger())
            return error("identity_version_mismatch");
        expected=decode(profile.value("key"));
        if (expected.size()!=33) return error("prekey_storage");
        if (claim && target && !entries.value(target).listed) return error("prekey_not_ready");
    }
    if (claim) {
        auto bundle = directory.claim(to,owner,serial,expected);
        if (!bundle.error.isEmpty()) return error(bundle.error);
        if (target) write(*target,"inventory",{{"stock",directory.available(to)},{"epoch",directory.generation(to)}});
        QJsonObject fields{{"id",id},{"from",f.value("to")},{"material",QString::fromLatin1(bundle.data.toBase64())}};
        if (accounts) fields.insert("generation",generation);
        write(s,"bundle",fields);
        return;
    }
    if (spool) {
        const auto issue=spool->save(owner,to,serial,bytes,QDateTime::currentSecsSinceEpoch());
        if (!issue.isEmpty()) return error(issue);
        write(s,"ack",{{"id",id},{"state",target ? "stored" : "queued"}});
        if (target) dispatch(*target);
        return;
    }
    if (!write(*target,"sealed",{{"from",entry.profile.value("account")},{"id",id},{"cipher",f.value("cipher")}}))
        return error("unavailable");
    write(s,"ack",{{"id",id}});
}
