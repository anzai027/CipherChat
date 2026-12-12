#include "accounts.h"
#include "groupledger.h"
#include "messenger.h"
#include "secure.h"
#include "spool.h"
#include "timing.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <windows.h>
#include <psapi.h>
#include <cmath>
#include <vector>

namespace {
class Meter final : public MessageRouter {
public:
    Meter(const QString &path,Accounts &accounts,Spool &spool,GroupLedger &groups)
        : router(path,&accounts,&spool,&groups) {}
    void route(ClientSession &session,const Message &message) override {
        if (message.type=="group_send") {
            auto &set=message.fields.value("receipt").toBool() ? receipts : ciphers;
            set.insert(message.fields.value("id").toString());
        }
        router.route(session,message);
    }
    void remove(ClientSession &session) override { router.remove(session); }
    SecureRouter router;
    QSet<QString> receipts,ciphers;
};

bool wait(const std::function<bool()> &ready,int timeout=15000) {
    return QTest::qWaitFor(ready,timeout);
}
double percentile(QList<double> rows,double percentile) {
    if (rows.isEmpty()) return -1;
    std::sort(rows.begin(),rows.end());
    return rows.at(qBound<qsizetype>(0,qsizetype(std::ceil(rows.size()*percentile))-1,rows.size()-1));
}
QVariantList page(Messenger &client,const QString &room) {
    return client.groupHistory(room).value("rows").toList();
}
struct Usage {
    quint64 cpu=0, writes=0, bytes=0, working=0;
};
Usage usage() {
    const auto process=GetCurrentProcess();
    FILETIME opened{},closed{},kernel{},user{};
    IO_COUNTERS io{};
    PROCESS_MEMORY_COUNTERS mem{};
    if (!GetProcessTimes(process,&opened,&closed,&kernel,&user) ||
        !GetProcessIoCounters(process,&io) || !GetProcessMemoryInfo(process,&mem,sizeof(mem))) return {};
    const auto ticks=[](FILETIME time){ return (quint64(time.dwHighDateTime)<<32)|time.dwLowDateTime; };
    return {ticks(kernel)+ticks(user),io.WriteOperationCount,io.WriteTransferCount,mem.PeakWorkingSetSize};
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto size=app.arguments().value(1).toInt(), total=app.arguments().value(2).toInt();
    if (size<3 || size>50 || total<2 || total>30) return 2;
    qputenv("CIPHERCHAT_TIMING","1");
    QTemporaryDir temp;
    if (!temp.isValid()) return 2;
    const auto cert=temp.filePath("cert"), path=temp.filePath("accounts.sqlite");
    QProcess certs;
    certs.start(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert});
    if (!certs.waitForFinished(30000) || certs.exitStatus()!=QProcess::NormalExit || certs.exitCode()!=0) return 2;
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger groups(path,size);
    Meter meter(path,accounts,spool,groups);
    ChatServer server(&meter);
    if (!accounts.ready() || !spool.ready() || !groups.ready() ||
        !server.start(cert+"/server.pem",cert+"/server.key",0).isEmpty()) return 2;
    qInfo()<<"GROUP_LOAD started";
    auto fail=[](QString stage) { qCritical().noquote()<<"GROUP_LOAD_FAIL"<<stage; return 1; };
    std::vector<std::unique_ptr<Messenger>> clients;
    QList<QUuid> ids;
    const auto password=QByteArray("synthetic-group-load-123");
    for (int i=0;i<size;++i) {
        const auto name="user"+QString::number(i);
        const auto file=temp.filePath(name);
        {
            Device device(file);
            const auto identity=device.identity();
            const auto address=device.address();
            if (!identity.ok() || !accounts.enroll(address.account,address.device,identity.data,name,name,password).isEmpty())
                return fail("fixture_enroll");
            for (const auto &id : ids)
                if (!accounts.relate(id,address.account,"request").isEmpty() ||
                    !accounts.relate(address.account,id,"accept").isEmpty()) return fail("fixture_contacts");
            ids.append(address.account);
        }
        clients.push_back(std::make_unique<Messenger>(file,true));
    }
    qInfo()<<"GROUP_LOAD provisioned"<<size;
    QList<QJsonObject> views(size);
    QMap<QString,int> notices;
    QElapsedTimer clock;
    clock.start();
    for (int i=0;i<size;++i) {
        auto &client=*clients.at(i);
        bool online=false;
        const auto ready=QObject::connect(&client,&Messenger::online,[&]{ online=true; });
        QObject::connect(&client,&Messenger::groupsChanged,[&,i](const QJsonArray &rows) {
            views[i]=rows.isEmpty() ? QJsonObject{} : rows.first().toObject();
        });
        QObject::connect(&client,&Messenger::notice,[&](const QString &value){ ++notices[value]; });
        client.loginAccount("localhost",server.port(),cert+"/ca.pem","user"+QString::number(i),
                            "user"+QString::number(i),QString::fromLatin1(password),false);
        if (!wait([&]{ return online; })) return fail("login "+QString::number(i));
        QObject::disconnect(ready);
        const auto next=clock.elapsed()+200;
        if (!wait([&]{ return clock.elapsed()>=next; })) return fail("login_rate");
    }
    const auto login=clock.elapsed();
    qInfo()<<"GROUP_LOAD logged in"<<size;
    auto &owner=*clients.front();
    for (int i=1;i<size;++i) {
        auto &client=*clients.at(i);
        if (!owner.accept(client.address()) || !client.accept(owner.address())) return fail("identity_accept");
        const auto number=owner.number(client.address());
        if (number.isEmpty() || client.number(owner.address())!=number ||
            !owner.verify(client.address(),number) || !client.verify(owner.address(),number)) return fail("identity_verify");
    }
    owner.groupAction({},"create",{},"Isolated load");
    if (!wait([&]{ return views[0].value("epoch")==1; })) return fail("create");
    const auto room=views[0].value("room").toString();
    for (int i=1;i<size;++i) {
        const auto next=clock.elapsed()+260;
        if (!wait([&]{ return clock.elapsed()>=next; })) return fail("write_rate");
        owner.groupAction(room,"invite",clients.at(i)->address());
        if (!wait([&]{ return views[i].value("invited").toBool() && views[0].value("epoch")==i*2; }))
            return fail("invite "+QString::number(i));
        clients.at(i)->groupAction(room,"accept");
        if (!wait([&]{ return views[0].value("epoch")==i*2+1; })) return fail("join "+QString::number(i));
    }
    if (!wait([&]{ return std::all_of(views.cbegin(),views.cend(),[&](const auto &row){
        return row.value("epoch")==size*2-1;
    }); })) return fail("sync_all");
    const auto setup=clock.elapsed();
    qInfo()<<"GROUP_LOAD synchronized"<<size;
    QList<double> member, complete;
    QJsonArray samples;
    const auto writes=timing::calls(timing::Step::Persist), protect=timing::calls(timing::Step::Protect);
    const auto encrypt=timing::calls(timing::Step::Encrypt), decrypt=timing::calls(timing::Step::Decrypt);
    const auto before=usage();
    for (int sent=0;sent<total;++sent) {
        const auto start=clock.nsecsElapsed();
        const auto text=QString::number(sent).rightJustified(4,'0')+QString(1020,'x');
        const auto message=owner.sendGroup(room,text);
        if (message.isEmpty()) return fail("send");
        QSet<int> received;
        QJsonArray delays;
        if (!wait([&]{
            for (int i=1;i<size;++i) {
                if (received.contains(i)) continue;
                const auto rows=page(*clients.at(i),room);
                if (rows.isEmpty()) continue;
                const auto row=rows.last().toMap();
                if (row.value("id")==message && row.value("body")==text) {
                    const auto ms=(clock.nsecsElapsed()-start)/1000000.0;
                    delays.append(ms); member.append(ms); received.insert(i);
                }
            }
            const auto rows=page(owner,room);
            if (rows.size()!=sent+1 || received.size()!=size-1) return false;
            const auto targets=rows.last().toMap().value("targets").toList();
            return targets.size()==size-1 && std::all_of(targets.cbegin(),targets.cend(),[](const auto &row){
                return row.toMap().value("progress").toInt()==2;
            });
        },90000)) {
            qCritical()<<"recipients"<<received.size()<<"ciphers"<<meter.ciphers.size()<<"receipts"<<meter.receipts.size()<<notices;
            return fail("complete "+QString::number(sent));
        }
        const auto ms=(clock.nsecsElapsed()-start)/1000000.0;
        complete.append(ms);
        samples.append(QJsonObject{{"message_index",sent},{"all_authenticated_ms",ms},{"member_ms",delays}});
    }
    const auto after=usage();
    const auto elapsed=clock.elapsed()-setup;
    int duplicates=0;
    for (int i=1;i<size;++i) duplicates+=std::abs(int(page(*clients.at(i),room).size())-total);
    const int expected=(size-1)*total;
    if (meter.ciphers.size()!=expected || meter.receipts.size()!=expected || duplicates)
        return fail("accounting");
    const QList<double> steady=complete.mid(1);
    QJsonObject errors;
    for (auto row=notices.cbegin(); row!=notices.cend(); ++row) errors.insert(row.key(),row.value());
    const QJsonObject output{{"members",size},{"logical",total},{"message_bytes",1024},
        {"ciphers",qint64(meter.ciphers.size())},{"deliveries",qint64(member.size())},
        {"authenticated_receipts",qint64(meter.receipts.size())},{"lost",expected-qint64(member.size())},
        {"duplicate_history_rows",duplicates},{"login_ms",login},{"setup_ms",setup},{"elapsed_ms",elapsed},
        {"first_ms",complete.first()},{"logical_per_s",total*1000.0/elapsed},{"cipher_per_s",expected*1000.0/elapsed},
        {"member_p50_ms",percentile(member,.50)},{"member_p95_ms",percentile(member,.95)},
        {"member_p99_ms",percentile(member,.99)},{"done_p50_ms",percentile(steady,.50)},
        {"done_p95_ms",percentile(steady,.95)},{"done_p99_ms",percentile(steady,.99)},
        {"device_persist",qint64(timing::calls(timing::Step::Persist)-writes)},
        {"dpapi_protect",qint64(timing::calls(timing::Step::Protect)-protect)},
        {"signal_encrypt",qint64(timing::calls(timing::Step::Encrypt)-encrypt)},
        {"signal_decrypt",qint64(timing::calls(timing::Step::Decrypt)-decrypt)},
        {"process_cpu_ms",double(after.cpu-before.cpu)/10000.0},{"process_write_bytes",qint64(after.bytes-before.bytes)},
        {"process_write_ops",qint64(after.writes-before.writes)},{"process_peak_working_set",qint64(after.working)},
        {"notices",errors},{"samples",samples}};
    puts(QJsonDocument(output).toJson(QJsonDocument::Compact).constData());
    return 0;
}
