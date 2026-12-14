#include "probe.h"
#include "accounts.h"
#include "blobstore.h"
#include "directory.h"
#include "groupledger.h"
#include "messenger.h"
#include "secure.h"
#include "spool.h"
#include "timing.h"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QProcess>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <windows.h>
#include <psapi.h>
#include <array>
#include <cstdio>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QFile>

#include <QThread>
#include <QTimer>
namespace {
QFile trace;
QElapsedTimer elapsed;
int sequence=0;
int roundId=0;
void record(const char *stage,const Device::Group &group,const QUuid &id,const QUuid &peer,qint64 value) {
    if (++sequence>160000) return;
    const auto uuid=[](const QUuid &key){return key.toByteArray(QUuid::WithoutBraces);};
    const auto line=QByteArray::number(roundId)+','+QByteArray::number(elapsed.nsecsElapsed()/1000)+','+
        QByteArray::number(quintptr(QThread::currentThreadId()))+','+stage+','+uuid(group.message)+','+
        uuid(id)+','+uuid(peer)+','+QByteArray::number(group.epoch)+','+QByteArray::number(value)+'\n';
    if (trace.write(line)!=line.size()) qFatal("trace write failed");
}
}

namespace {
constexpr int size=20;
constexpr int senders=3;
constexpr int minimum=100;
constexpr int burst=7;
constexpr int deadline=150000;

bool wait(const std::function<bool()> &ready,int timeout=deadline) {
    return QTest::qWaitFor(ready,timeout);
}

class Meter final : public MessageRouter {
public:
    Meter(const QString &path,Accounts &accounts,Spool &spool,GroupLedger &groups,BlobStore &blobs)
        : router(std::make_unique<SecureRouter>(path,&accounts,&spool,&groups,&blobs)) {}

    void restart(const QString &path,Accounts &accounts,Spool &spool,GroupLedger &groups,BlobStore &blobs) {
        router.reset();
        router=std::make_unique<SecureRouter>(path,&accounts,&spool,&groups,&blobs);
    }

    void route(ClientSession &session,const Message &message) override {
        if (message.type=="hello") ++hellos;
        if (message.type=="proof") ++proofs;
        if (message.type=="blob_finish") ++objects;
        if (message.type=="blob_chunk") upload+=QByteArray::fromBase64(
            message.fields.value("data").toString().toLatin1()).size();
        if (message.type=="group_send" && message.fields.value("receipt").toBool() &&
            session.name==fault && waiting.isEmpty()) {
            waiting=message.fields;
            return;
        }
        if (message.type=="group_send" && message.fields.value("receipt").toBool() &&
            !waiting.isEmpty() && message.fields.value("id")==waiting.value("id")) {
            ++receiptRetries;
            if (message.fields!=waiting) ++changed;
        }
        if (message.type=="group_send" && !message.fields.value("receipt").toBool()) {
            const auto id=message.fields.value("id").toString();
            const auto hash=QCryptographicHash::hash(QJsonDocument(message.fields).toJson(QJsonDocument::Compact),
                                                     QCryptographicHash::Sha256);
            if (frames.contains(id)) {
                ++retries;
                if (frames.value(id)!=hash) ++changed;
            } else {
                frames.insert(id,hash);
                envelopes+=QByteArray::fromBase64(message.fields.value("cipher").toString().toLatin1()).size();
            }
        }
        router->route(session,message);
        if (observe) observe();
    }

    void remove(ClientSession &session) override { router->remove(session); }
    QHash<QString,QByteArray> frames;
    int retries=0, changed=0, hellos=0, proofs=0, receiptRetries=0;
    QString fault;
    int objects=0;
    qint64 upload=0,envelopes=0;
    QJsonObject waiting;
    std::function<void()> observe;

private:
    std::unique_ptr<SecureRouter> router;
};

struct Client {
    std::unique_ptr<Messenger> wire;
    QString name;
    QString id;
    QString reason;
    QJsonObject room;
    bool online=false;
};

struct Sample {
    QString id;
    QString body;
    int sender=0;
};

QVariantList targets(Client &client,const QString &room,const Sample &sample) {
    qint64 cursor=0;
    do {
        const auto page=client.wire->groupHistory(room,cursor,sample.body.first(10));
        for (const auto &value : page.value("rows").toList()) {
            const auto row=value.toMap();
            if (row.value("id")==sample.id) return row.value("targets").toList();
        }
        const auto next=page.value("next").toLongLong();
        if (cursor && next>=cursor) return {};
        cursor=next;
    } while (cursor);
    return {};
}

void output(const QJsonObject &row) {
    puts(QJsonDocument(row).toJson(QJsonDocument::Compact).constData());
    fflush(stdout);
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if (!SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED)) return 2;
    const auto awake=qScopeGuard([]{ SetThreadExecutionState(ES_CONTINUOUS); });
    qputenv("CIPHERCHAT_TIMING","1");
    QTimer heartbeat;
    roundId=qEnvironmentVariableIntValue("CIPHERCHAT_GROUP_ROUND");
    if (roundId>0) {
        trace.setFileName(QString("group-%1.csv").arg(roundId));
        if (!trace.open(QIODevice::WriteOnly|QIODevice::NewOnly)) return 2;
        trace.write("round,us,thread,stage,message,request,peer,epoch,value\n");
        elapsed.start();
        probe::sink=record;
        heartbeat.setTimerType(Qt::PreciseTimer);
        QObject::connect(&heartbeat,&QTimer::timeout,[last=qint64(0)]() mutable {
            const auto now=elapsed.elapsed();
            if (now-last>125) probe::point("loop.gap",{},{},{},now-last);
            last=now;
        });
        heartbeat.start(100);
    }
    const auto finish=qScopeGuard([]{probe::sink=nullptr; if (trace.isOpen()) trace.close();});
    QTemporaryDir temp;
    if (!temp.isValid()) return 2;
    const auto cert=temp.filePath("cert"), path=temp.filePath("accounts.sqlite");
    QProcess certs;
    certs.start(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert});
    if (!certs.waitForFinished(30000) || certs.exitStatus()!=QProcess::NormalExit || certs.exitCode()!=0) return 2;
    Accounts accounts(path);
    Spool spool(path);
    Directory directory(path);
    GroupLedger groups(path);
    BlobStore blobs(temp.path());
    Meter meter(path,accounts,spool,groups,blobs);
    const bool mixed=qEnvironmentVariableIntValue("CIPHERCHAT_GROUP_MIXED")==1;
    auto server=std::make_unique<ChatServer>(&meter);
    if (!accounts.ready() || !spool.ready() || !directory.ready() || !groups.ready() || !blobs.ready() ||
        !server->start(cert+"/server.pem",cert+"/server.key",0).isEmpty()) return 2;

    std::array<Client,size> clients;
    QJsonObject notices;
    QElapsedTimer clock;
    clock.start();
    const auto fail=[&](const QString &stage) {
        output({{"failure",stage},{"wire_ids",meter.frames.size()},{"wire_retries",meter.retries},
                {"tls_hellos",meter.hellos},{"login_proofs",meter.proofs},
                {"notices",notices},{"elapsed_ms",clock.elapsed()}});
        return 1;
    };
    const auto login=[&](Client &client,bool create) {
        client.online=false;
        client.room={};
        client.reason.clear();
        client.wire=std::make_unique<Messenger>(temp.filePath(client.name),true);
        QObject::connect(client.wire.get(),&Messenger::online,[&client]{ client.online=true; });
        QObject::connect(client.wire.get(),&Messenger::stopped,[&client](const QString &reason){
            client.online=false;
            client.reason=reason;
        });
        QObject::connect(client.wire.get(),&Messenger::groupsChanged,[&client](const QJsonArray &rows) {
            client.room=rows.isEmpty() ? QJsonObject{} : rows.first().toObject();
        });
        QObject::connect(client.wire.get(),&Messenger::notice,[&](const QString &code){
            notices.insert(code,notices.value(code).toInt()+1);
        });
        QDeadlineTimer rate(205);
        client.wire->loginAccount("127.0.0.1",server->port(),cert+"/ca.pem",client.name,client.name,
                                  "synthetic-capacity-test-123",create);
        if (!wait([&]{return !client.reason.isEmpty() || (client.online && rate.hasExpired());},30000) ||
            !client.online) return false;
        client.id=client.wire->address();
        return !client.id.isEmpty();
    };
    for (int i=0;i<size;++i) {
        clients[i].name="member"+QString::number(i);
        if (!login(clients[i],true)) return fail(QString("register %1 %2").arg(i).arg(clients[i].reason));
    }
    const auto trust=[&](Client &one,Client &two) {
        one.wire->accountAction("contact",{{"to",two.id},{"action","request"}});
        if (!wait([&]{return !accounts.relations(QUuid(two.id)).value("requests").toArray().isEmpty();},5000))
            return false;
        two.wire->accountAction("contact",{{"to",one.id},{"action","accept"}});
        if (!wait([&]{return accounts.friends(QUuid(one.id),QUuid(two.id));},5000) ||
            !wait([&]{return one.wire->accept(two.id) && two.wire->accept(one.id);},5000)) return false;
        const auto number=one.wire->number(two.id);
        return !number.isEmpty() && number==two.wire->number(one.id) &&
            one.wire->verify(two.id,number) && two.wire->verify(one.id,number);
    };
    for (int i=0;i<senders;++i)
        for (int j=i+1;j<size;++j)
            if (!trust(clients[i],clients[j])) return fail(QString("trust %1 %2").arg(i).arg(j));

    auto &owner=clients.front();
    owner.wire->groupAction({},"create",{},"Capacity fixture");
    if (!wait([&]{return owner.room.value("epoch")==1;},10000)) return fail("create");
    const auto room=owner.room.value("room").toString();
    for (int i=1;i<size;++i) {
        QDeadlineTimer rate(260);
        if (!wait([&]{return rate.hasExpired();})) return fail("event pacing");
        owner.wire->groupAction(room,"invite",clients[i].id);
        if (!wait([&]{return clients[i].room.value("invited").toBool() &&
                             owner.room.value("epoch")==i*2;},10000)) return fail("invite "+QString::number(i));
        clients[i].wire->groupAction(room,"accept");
        if (!wait([&]{return owner.room.value("epoch")==i*2+1;},10000)) return fail("join "+QString::number(i));
    }
    const auto current=[&](const Client &client){return client.room.value("epoch")==size*2-1;};
    if (!wait([&]{return std::all_of(clients.cbegin(),clients.cend(),current);},15000))
        return fail("sync");
    if (app.arguments().contains("--attachments")) {
        const auto cpu=[]() -> qint64 {
            FILETIME created,exited,kernel,user;
            if (!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)) return -1;
            const auto ticks=[](FILETIME t) { return (quint64(t.dwHighDateTime)<<32)+t.dwLowDateTime; };
            return (ticks(kernel)+ticks(user))/10000;
        };
        const auto before=cpu();
        const QByteArray body(1024*1024,'x');
        QFile source(temp.filePath("test-file.dat"));
        if (!source.open(QIODevice::WriteOnly) || source.write(body)!=body.size() || !source.flush())
            return fail("attachment source");
        source.close();
        QSignalSpy result(owner.wire.get(),&Messenger::fileComplete);
        const auto start=clock.elapsed();
        if (!owner.wire->sendFile(room,true,source.fileName()) || !wait([&]{ return !result.isEmpty(); }) ||
            result.at(0).at(0).toString()!="envelope_attempted") return fail("attachment upload");
        const auto uploaded=clock.elapsed()-start;
        QVariantMap row;
        if (!wait([&] {
            const auto rows=owner.wire->groupHistory(room,0).value("rows").toList();
            if (rows.size()!=1) return false;
            row=rows.first().toMap();
            const auto states=row.value("targets").toList();
            return states.size()==size-1 && std::all_of(states.cbegin(),states.cend(),[](const auto &value){
                return value.toMap().value("progress").toInt()>=2;
            });
        })) return fail("attachment Signal acknowledgements");
        const auto delivered=clock.elapsed()-start;
        const auto message=row.value("id").toString();
        std::array<std::unique_ptr<QSignalSpy>,size> final;
        for (int i=1;i<size;++i) {
            auto &receiver=*clients[i].wire;
            final[i]=std::make_unique<QSignalSpy>(&receiver,&Messenger::fileComplete);
            if (!receiver.saveFile(room,true,message,temp.filePath(QString("export-%1.dat").arg(i))))
                return fail("start download "+QString::number(i));
        }
        if (!wait([&]{return std::all_of(final.cbegin()+1,final.cend(),[](const auto &spy){return !spy->isEmpty();});}))
            return fail("attachment download");
        for (int i=1;i<size;++i) {
            QFile file(temp.filePath(QString("export-%1.dat").arg(i)));
            if (final[i]->at(0).at(0).toString()!="authenticated" || !file.open(QIODevice::ReadOnly) || file.readAll()!=body)
                return fail("verify attachment "+QString::number(i));
        }
        if (meter.frames.size()!=size-1 || meter.objects!=1 || meter.envelopes<=0 || meter.upload!=1048940 || before<0 || cpu()<before) return fail("attachment accounting");
        PROCESS_MEMORY_COUNTERS memory{};
        if (!GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory))) return fail("process memory");
        output({{"result","pass"},{"members",size},{"plain_bytes",body.size()},{"upload_cipher_bytes",meter.upload},
                {"process_cpu_ms",cpu()-before},{"ciphertext_objects",meter.objects},{"signal_envelopes",meter.frames.size()},
                {"signal_cipher_bytes",meter.envelopes},{"verified_exports",size-1},
                {"upload_ms",uploaded},{"signal_delivery_ms",delivered-uploaded},
                {"all_downloads_ms",clock.elapsed()-start-delivered},
                {"process_peak_working_set",qint64(memory.PeakWorkingSetSize)}});
        return 0;
    }
    const auto stock=[&](const QString &stage) {
        QJsonArray values;
        for (const auto &client : clients) values.append(directory.available(QUuid(client.id)));
        output({{"stage",stage},{"prekeys_by_member",values},{"elapsed_ms",clock.elapsed()}});
        return values;
    };
    QJsonArray initial;
    if (!wait([&]{
        return std::all_of(clients.cbegin(),clients.cend(),[&](const auto &client) {
            return directory.available(QUuid(client.id))>=2;
        });
    },10000)) return fail("initial stock");
    initial=stock("ready");
    meter.fault=clients.back().name;
    for (int i=senders;i<size;++i) {
        auto &client=clients[i];
        client.wire->logout();
        if (!wait([&]{return !client.online;},10000)) return fail("offline");
        client.wire.reset();
    }
    const auto number=owner.wire->number(clients.back().id);
    if (mixed) {
        // 只在临时合成设备中调整官方签名记录的生成时间。
        Vault vault(temp.filePath(clients.back().name));
        QByteArray bytes;
        if (number.isEmpty() || vault.load(bytes)!=Vault::Status::Ok) return fail("rotation load");
        auto record=QJsonDocument::fromJson(bytes).object();
        auto engine=QJsonDocument::fromJson(QByteArray::fromBase64(record["engine"].toString().toLatin1())).object();
        auto key=engine["signed"].toArray();
        if (key.size()<10 || key.at(key.size()-9).toInt()!=41) return fail("rotation format");
        const auto birth=QDateTime::currentMSecsSinceEpoch()-8LL*86400000;
        for (int i=0;i<8;++i) key[key.size()-8+i]=int((birth>>(8*i))&255);
        engine["signed"]=key;
        record["engine"]=QString::fromLatin1(QJsonDocument(engine).toJson(QJsonDocument::Compact).toBase64());
        if (vault.save(QJsonDocument(record).toJson(QJsonDocument::Compact))!=Vault::Status::Ok)
            return fail("rotation save");
    }
    const auto count=[&]{
        int pending=0;
        for (int i=senders;i<size;++i)
            pending+=int(spool.fetch(QUuid(clients[i].id),QDateTime::currentSecsSinceEpoch()).size());
        return pending;
    };
    const auto writes=timing::calls(timing::Step::Persist), protect=timing::calls(timing::Step::Protect);
    const auto encrypt=timing::calls(timing::Step::Encrypt), decrypt=timing::calls(timing::Step::Decrypt);
    const auto start=clock.elapsed();
    QList<Sample> samples;
    int peak=0;
    int offlinePeak=0;
    const auto connection=QUuid::createUuid().toString();
    auto db=QSqlDatabase::addDatabase("QSQLITE",connection);
    const auto close=qScopeGuard([&]{ db.close(); db={}; QSqlDatabase::removeDatabase(connection); });
    db.setDatabaseName(path);
    if (!db.open()) return fail("queue monitor");
    const auto pending=[&] {
        QSqlQuery query(db);
        return query.exec("SELECT count(*) FROM envelopes WHERE cipher IS NOT NULL") && query.next() ?
            query.value(0).toInt() : -1;
    };
    bool monitor=true;
    meter.observe=[&] {
        QSqlQuery query(db);
        query.prepare("SELECT count(*) FROM envelopes WHERE sender=? AND cipher IS NOT NULL");
        query.addBindValue(QUuid(owner.id).toRfc4122());
        if (!query.exec() || !query.next()) { monitor=false; return; }
        peak=qMax(peak,query.value(0).toInt());
        offlinePeak=qMax(offlinePeak,count());
    };
    const auto stop=qScopeGuard([&]{meter.observe={};});
    const auto send=[&](int sender,int index) {
        const auto body="CAP-"+QString::number(index).rightJustified(4,'0')+"-:"+QString(1014,'x');
        const auto id=clients[sender].wire->sendGroup(room,body);
        if (id.isEmpty()) return false;
        samples.append({id,body,sender});
        return true;
    };
    const auto progress=[&](const Sample &sample,int state,bool offline) {
        const auto rows=targets(clients[sample.sender],room,sample);
        if (rows.size()!=size-1) return false;
        for (const auto &value : rows) {
            const auto row=value.toMap();
            bool present=true;
            if (offline)
                for (int i=senders;i<size;++i) present &= row.value("account")!=clients[i].id;
            if (present && row.value("progress").toInt()<state) return false;
        }
        return true;
    };
    for (int i=0;i<burst;++i) {
        if (i==burst-1) {
            const auto recipient=QString::fromLatin1(QUuid(clients.back().id).toRfc4122().toHex());
            const auto trigger="CREATE TRIGGER reject_capacity_delivery BEFORE INSERT ON envelopes "
                "WHEN NEW.recipient=X'"+recipient+"' BEGIN SELECT RAISE(ABORT,'synthetic queue failure'); END";
            if (!QSqlQuery(db).exec(trigger)) return fail("install synthetic fault");
        }
        if (!send(0,i)) return fail("offline send "+QString::number(i));
        if (!wait([&]{return meter.frames.size()==(i+1)*(size-1);}))
            return fail("offline frames "+QString::number(i));
        const int expected=(i+1)*(size-senders)-(i==burst-1 ? 1 : 0);
        if (!wait([&]{return count()==expected && progress(samples.last(),2,true);}))
            return fail("offline wave "+QString::number(i));
    }
    meter.observe={};
    const auto queued=stock("offline_saturated");
    if (!monitor || offlinePeak!=burst*(size-senders)-1 || notices.value("spool_storage").toInt()!=1 ||
        queued.at(size-1).toInt()>=initial.at(size-1).toInt()) return fail("capacity or initial claim");
    const auto sent=meter.frames.size();
    if (send(0,burst) || notices.value("group_queue_full").toInt()!=1 ||
        meter.frames.size()!=sent) return fail("client queue limit");
    QStringList retry;
    for (const auto &sample : std::as_const(samples))
        for (const auto &value : targets(owner,room,sample)) {
            const auto row=value.toMap();
            if (row.value("progress").toInt()==0) retry.append(row.value("id").toString());
        }
    if (retry.size()!=1 || !QSqlQuery(db).exec("DROP TRIGGER reject_capacity_delivery"))
        return fail("partial target count or clear synthetic fault");
    output({{"stage","saturation"},{"offline_pending_peak",offlinePeak},{"sender_queue_peak",peak},
            {"local_group_queue_full",notices.value("group_queue_full").toInt()},{"retry_targets",retry.size()}});

    for (int i=senders;i<size;++i) {
        if (!login(clients[i],false)) return fail(QString("reconnect login %1 %2").arg(i).arg(clients[i].reason));
        if (!wait([&]{return current(clients[i]);},20000))
            return fail(QString("reconnect group sync %1 %2").arg(i).arg(clients[i].reason));
    }
    for (const auto &id : retry)
        if (!wait([&]{return owner.wire->retryGroup(id);},20000)) return fail("resubmit exact ciphertext");
    if (!wait([&]{return std::all_of(samples.cbegin(),samples.cend(),[&](const auto &sample){
        return progress(sample,2,false);
    });})) return fail("offline replay");
    if (meter.receiptRetries<1 || meter.changed ||
        !wait([&]{return count()==0;},30000)) {
        output({{"stage","offered_after_reconnect"},{"remaining",count()},
                {"same_receipt_retries",meter.receiptRetries},{"changed_originals",meter.changed}});
        return fail("offline queue consumption");
    }
    if (!wait([&]{return directory.available(QUuid(clients.back().id))>queued.at(size-1).toInt();},10000))
        return fail("replenishment");
    stock("reconnected");
    for (int i=1;i<size;++i) {
        auto &client=clients[i];
        client.wire->groupSeen(room);
        if (!wait([&]{return std::all_of(samples.cbegin(),samples.cend(),[&](const auto &sample){
            const auto rows=targets(owner,room,sample);
            return std::any_of(rows.cbegin(),rows.cend(),[&](const auto &value){
                const auto row=value.toMap();
                return row.value("account")==client.id && row.value("progress").toInt()==3;
            });
        });})) return fail("offline read "+QString::number(i));
    }

    if (mixed) {
        if (!wait([&]{return directory.generation(QUuid(clients.back().id))==2 && pending()==0;}))
            return fail("rotated inventory or drain");
        if (owner.wire->number(clients.back().id)!=number) return fail("rotation identity");
        for (auto &client : clients) client.wire->logout();
        if (!wait([&]{return std::none_of(clients.cbegin(),clients.cend(),[](const auto &c){return c.online;});}))
            return fail("restart logout");
        for (auto &client : clients) client.wire.reset();
        server.reset();
        meter.restart(path,accounts,spool,groups,blobs);
        server=std::make_unique<ChatServer>(&meter);
        if (!server->start(cert+"/server.pem",cert+"/server.key",0).isEmpty()) return fail("restart listen");
        for (auto &client : clients) {
            const auto prior=client.id;
            if (!login(client,false) || prior!=client.id || !wait([&]{return current(client);},20000))
                return fail("restart login "+client.name+" "+client.reason);
        }
        if (owner.wire->number(clients.back().id)!=number) return fail("restart identity");
        stock("router_restart");
    }
    const bool soak=mixed && qEnvironmentVariableIntValue("CIPHERCHAT_GROUP_SOAK")==1;
    int total=minimum;
    int limited=0, invalid=0;
    std::vector<std::unique_ptr<Messenger>> guests;
    QSignalSpy receipts(owner.wire.get(),&Messenger::delivered);
    QSignalSpy incoming(clients[1].wire.get(),&Messenger::receivedMessage);
    QString direct;
    for (int i=burst;i<total;) {
        if (soak && i==burst) {
            for (int n=0;n<9;++n) {
                auto &guest=guests.emplace_back(std::make_unique<Messenger>(temp.filePath("guest"+QString::number(n))));
                QObject::connect(guest.get(),&Messenger::stopped,[&](const QString &why) {
                    if (why=="login_rate_limited") ++limited;
                    if (why=="invalid_credentials") ++invalid;
                });
                guest->loginAccount("127.0.0.1",server->port(),cert+"/ca.pem",{},"unknown",
                                    QUuid::createUuid().toString(),false);
            }
            direct=owner.wire->send(clients[1].id,"synthetic private during group");
            if (direct.isEmpty()) return fail("private submission");
        }
        const auto next=qMin(total,i+senders);
        for (int j=i;j<next;++j) if (!send(j%senders,j)) return fail("online send "+QString::number(j));
        const auto ready=[&](int state){
            for (int j=i;j<next;++j) if (!progress(samples.at(j),state,false)) return false;
            return true;
        };
        if (!wait([&]{return ready(2);})) return fail("online wave "+QString::number(i));
        for (auto &client : clients) client.wire->groupSeen(room);
        if (!wait([&]{return ready(3);})) return fail("online read "+QString::number(i));
        if (soak && i==burst) {
            if (!wait([&]{return limited+invalid==9 && receipts.size()==1 && incoming.size()==1;}) ||
                invalid==0 || limited<4 || receipts.first().first().toString()!=direct ||
                incoming.first().at(2).toString()!="synthetic private during group")
                return fail("concurrent login and private chat");
            output({{"stage","mixed_auth"},{"limited",limited},{"invalid",invalid}});
        }
        i=next;
        if (soak && i==total && clock.elapsed()-start<1800000) {
            if (total>=1000) return fail("soak duration");
            total+=senders;
        }
        output({{"stage","delivery"},{"logical",i},{"elapsed_ms",clock.elapsed()-start}});
    }
    if (!wait([&]{return std::all_of(samples.cbegin(),samples.cend(),[&](const auto &sample){
        return progress(sample,3,false);
    });})) return fail("authenticated read receipts");

    for (auto &client : clients) {
        QSet<QString> seen;
        qint64 cursor=0;
        do {
            const auto page=client.wire->groupHistory(room,cursor);
            if (page.value("error").toBool()) return fail("history page");
            for (const auto &value : page.value("rows").toList()) {
                const auto row=value.toMap();
                bool parsed=false;
                const auto index=row.value("body").toString().mid(4,4).toInt(&parsed);
                if (!parsed || index<0 || index>=samples.size()) return fail("history message index");
                const auto id=row.value("id").toString();
                const auto &sample=samples.at(index);
                if (seen.contains(id) || id!=sample.id || row.value("body")!=sample.body ||
                    row.value("sender")!=clients[sample.sender].id) return fail("history accounting");
                seen.insert(id);
            }
            cursor=page.value("next").toLongLong();
        } while (cursor);
        if (seen.size()!=total) return fail("lost logical history");
    }
    if (meter.frames.size()!=total*(size-1) || meter.retries<retry.size() || meter.changed!=0 ||
        !wait([&]{return pending()==0;},30000)) {
        output({{"stage","final_accounting"},{"remaining",pending()},
                {"exact_body_retries",meter.retries},{"changed_originals",meter.changed}});
        return fail("wire accounting");
    }
    PROCESS_MEMORY_COUNTERS mem{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(),&mem,sizeof(mem))) return fail("process memory");
    stock("final_inventory");
    output({{"result","pass"},{"members",size},{"senders",senders},{"logical",total},{"bytes",1024},
            {"independent_ciphertexts",meter.frames.size()},{"authenticated_deliveries",total*(size-1)},
            {"authenticated_reads",total*(size-1)},{"queue_peak",peak},{"offline_queue_peak",offlinePeak},
            {"queue_final",pending()},
            {"lost",0},{"duplicate_history_rows",0},{"exact_retries",meter.retries},
            {"exact_receipt_retries",meter.receiptRetries},
            {"device_persist",qint64(timing::calls(timing::Step::Persist)-writes)},
            {"dpapi_protect",qint64(timing::calls(timing::Step::Protect)-protect)},
            {"signal_encrypt",qint64(timing::calls(timing::Step::Encrypt)-encrypt)},
            {"signal_decrypt",qint64(timing::calls(timing::Step::Decrypt)-decrypt)},
            {"peak_working_set_bytes",qint64(mem.PeakWorkingSetSize)},{"elapsed_ms",clock.elapsed()-start},
            {"notices",notices}});
    return 0;
}
