#include "messenger.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <vector>
#include <windows.h>
#include <psapi.h>

namespace {
struct Client {
    QThread thread;
    Messenger *wire=nullptr;
    QString user, account, path;
    QJsonArray roster;
    int online=0, stopped=0;

    ~Client() { thread.quit(); thread.wait(); }
    void start() {
        auto *worker=new QObject;
        worker->moveToThread(&thread);
        QObject::connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
        thread.start();
        QMetaObject::invokeMethod(worker,[this,worker]{
            wire=new Messenger(path,true);
            wire->setParent(worker);
            account=wire->address();
        },Qt::BlockingQueuedConnection);
    }
    void post(auto run) {
        QMetaObject::invokeMethod(wire,[device=wire,run]{run(*device);},Qt::QueuedConnection);
    }
    auto call(auto run) {
        using Type=decltype(run(*wire));
        Type result{};
        QMetaObject::invokeMethod(wire,[&]{result=run(*wire);},Qt::BlockingQueuedConnection);
        return result;
    }
};
struct Sample {
    QString from, to, body;
    qint64 start, saved=0, opened=0, delivered=0, read=0;
};

QJsonObject resources(DWORD pid) {
    const auto handle=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if (!handle) return {};
    FILETIME start{}, end{}, kernel{}, user{};
    IO_COUNTERS io{};
    PROCESS_MEMORY_COUNTERS memory{};
    QJsonObject row;
    if (GetProcessTimes(handle,&start,&end,&kernel,&user) &&
        GetProcessIoCounters(handle,&io) && GetProcessMemoryInfo(handle,&memory,sizeof(memory))) {
        const auto ticks=[](FILETIME time) { return (quint64(time.dwHighDateTime)<<32)|time.dwLowDateTime; };
        row={{"cpu_ms",qint64((ticks(kernel)+ticks(user))/10000)},
             {"rss_peak",qint64(memory.PeakWorkingSetSize)},{"rss",qint64(memory.WorkingSetSize)},
             {"write_bytes",qint64(io.WriteTransferCount)}};
    }
    CloseHandle(handle);
    return row;
}
void ensure(bool valid,const char *why) {
    if (!valid) throw std::runtime_error(why);
}
void wait(const auto &ready,const char *why,int timeout=120000) {
    QElapsedTimer clock;
    clock.start();
    do {
        if (ready()) return;
        QTest::qWait(5);
    } while (clock.elapsed()<timeout);
    throw std::runtime_error(why);
}
qint64 percentile(QList<qint64> values,int percent) {
    if (values.isEmpty()) return 0;
    std::sort(values.begin(),values.end());
    return values.at((values.size()*percent+99)/100-1);
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.size()!=6) {
        std::fputs("Usage: account_load chat_server cert_dir clients messages soak_seconds\n",stderr);
        return 2;
    }
    const int count=args[3].toInt(), total=args[4].toInt(), duration=args[5].toInt();
    if (count<2 || count>100 || total<1 || total>100 || duration<0 || duration>7200) return 2;
    QTemporaryDir folder;
    QProcess server;
    QElapsedTimer clock;
    clock.start();
    QHash<QString,Sample> samples;
    std::vector<Client> clients(count);
    QString failure;
    int duplicates=0, reconnects=0, restarts=0, offline=0;
    auto guard=[&] {
        if (!failure.isEmpty()) throw std::runtime_error(failure.toStdString());
        ensure(server.state()==QProcess::Running,"server stopped");
    };
    auto await=[&](const auto &ready,const char *why) {
        wait([&]{guard(); return ready();},why);
    };
    const QString password="account-load-synthetic-password", ca=args[2]+"/ca.pem";
    quint16 port=0;
    auto start=[&] {
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("CIPHERCHAT_SERVER_DATA",folder.path());
        server.setProcessEnvironment(env);
        server.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        server.start(QFileInfo(args[1]).absoluteFilePath(),{args[2]+"/server.pem",args[2]+"/server.key",QString::number(port)});
        ensure(server.waitForStarted() && server.waitForReadyRead(),"server startup");
        const auto line=server.readLine();
        const auto found=QRegularExpression("local port (\\d+)").match(QString::fromLatin1(line));
        ensure(found.hasMatch(),"server startup response");
        port=found.captured(1).toUShort();
    };
    auto login=[&](Client &client,bool create) {
        const auto before=client.online;
        client.post([=,user=client.user](Messenger &wire){
            wire.loginAccount("127.0.0.1",port,ca,user,user,password,create);
        });
        await([&]{return client.online==before+1;},"account login");
        QTest::qWait(175);
    };
    auto submit=[&](int index,int peer,int serial) {
        auto &a=clients[index], &b=clients[peer];
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto text=QString("%1:%2:").arg(index).arg(serial).leftJustified(1024,'x');
        samples.insert(id,{a.account,b.account,text,clock.nsecsElapsed()});
        a.post([to=b.account,text,id](Messenger &wire){wire.send(to,text,id);});
        return id;
    };
    auto receive=[&](const QString &id, qint64 Sample::*field) {
        return samples.value(id).*field>0;
    };
    try {
        ensure(folder.isValid(),"temporary directory");
        start();
        for (int i=0;i<count;++i) {
            auto &client=clients[i];
            client.user="fixture"+QString::number(i);
            client.path=folder.filePath(client.user);
            client.start();
            QObject::connect(client.wire,&Messenger::online,&app,[&client]{++client.online;});
            QObject::connect(client.wire,&Messenger::stopped,&app,[&client,&failure](const QString &reason) {
                ++client.stopped;
                if (reason!="closed" && reason!="reconnecting") failure=reason;
            });
            QObject::connect(client.wire,&Messenger::roster,&app,[&client](const QJsonArray &rows){client.roster=rows;});
            QObject::connect(client.wire,&Messenger::notice,&app,[&](const QString &reason) {
                if (reason!="duplicate" && reason!="contact_updated") failure=reason;
            });
            QObject::connect(client.wire,&Messenger::result,&app,[&](const QString &id,bool ok,const QString &reason) {
                if (!samples.contains(id)) return;
                if (ok) samples[id].saved=clock.nsecsElapsed();
                else if (reason!="delivery_unknown") failure=reason;
            });
            QObject::connect(client.wire,&Messenger::receivedMessage,&app,
                             [&,i](const QString &from,const QString &id,const QString &text,const QString &) {
                auto it=samples.find(id);
                if (it==samples.end() || it->from!=from || it->to!=clients[i].account || it->body!=text) failure="unexpected plaintext";
                else if (it->opened) ++duplicates;
                else it->opened=clock.nsecsElapsed();
            });
            auto receipt=[&,i](const QString &id,qint64 Sample::*field) {
                auto it=samples.find(id);
                if (it==samples.end() || it->from!=clients[i].account || !it->opened) failure="unexpected receipt";
                else if ((*it).*field) ++duplicates;
                else (*it).*field=clock.nsecsElapsed();
            };
            QObject::connect(client.wire,&Messenger::delivered,&app,[receipt](const QString &id){receipt(id,&Sample::delivered);});
            QObject::connect(client.wire,&Messenger::read,&app,[receipt](const QString &id){receipt(id,&Sample::read);});
            login(client,true);
        }
        for (auto &client : clients) client.post([](Messenger &wire){wire.logout();});
        await([&]{return std::ranges::all_of(clients,[](const auto &c){return c.stopped==1;});},"registered logout");
        const auto logins=clock.elapsed();
        for (auto &client : clients) login(client,false);
        const auto logged=clock.elapsed();
        for (int i=0;i<(count==2 ? 1 : count);++i) {
            auto &a=clients[i], &b=clients[(i+1)%count];
            bool invited=false;
            const auto gate=QObject::connect(b.wire,&Messenger::accountEvent,&app,[&](const QString &,const QJsonObject &data){
                for (const auto &row : data.value("requests").toArray())
                    if (row.toObject().value("account")==a.account) invited=true;
            });
            a.post([peer=b.account](Messenger &wire){wire.accountAction("contact",{{"to",peer},{"action","request"}});});
            await([&]{return invited;},"friend invitation");
            QObject::disconnect(gate);
            b.post([peer=a.account](Messenger &wire){wire.accountAction("contact",{{"to",peer},{"action","accept"}});});
            const auto listed=[](const Client &client,const QString &peer) {
                return std::ranges::any_of(client.roster,[&](const auto &row){
                    return row.toObject().value("account")==peer;
                });
            };
            await([&]{return listed(a,b.account) && listed(b,a.account);},"friend authorization");
            ensure(a.call([&](Messenger &wire){return wire.accept(b.account);}) &&
                   b.call([&](Messenger &wire){return wire.accept(a.account);}),"friend identity");
        }
        const auto first=clock.elapsed();
        for (int i=0;i<count;++i) {
            const auto id=submit(i,(i+1)%count,-1);
            await([&]{return receive(id,&Sample::delivered);},"first session");
            clients[(i+1)%count].post([peer=clients[i].account](Messenger &wire){wire.historySeen(peer);});
            await([&]{return receive(id,&Sample::read);},"first read receipt");
        }
        const auto established=clock.elapsed();
        samples.clear();
        const auto begin=clock.elapsed();
        QList<qint64> delays, saved, reads;
        qint64 stable=0, history=0, receiptPhase=0;
        int sent=0, opened=0, delivered=0, read=0, unconfirmed=0;
        std::mt19937 random(501);
        QJsonArray snapshots;
        do {
            for (int msg=0;msg<total;++msg) {
                const auto tick=clock.elapsed();
                QStringList ids;
                for (int i=0;i<count;++i) ids.append(submit(i,(i+1)%count,sent+i));
                await([&]{return std::ranges::all_of(ids,[&](const auto &id){return receive(id,&Sample::delivered);});},"delivery receipts");
                stable+=clock.elapsed()-tick;
                const auto mark=clock.elapsed();
                for (int i=0;i<count;++i)
                    clients[(i+1)%count].post([peer=clients[i].account](Messenger &wire){wire.historySeen(peer);});
                await([&]{return std::ranges::all_of(ids,[&](const auto &id){return receive(id,&Sample::read);});},"read receipts");
                receiptPhase+=clock.elapsed()-mark;
                for (const auto &id : ids) {
                    const auto packet=samples.take(id);
                    ensure(packet.opened && packet.delivered && packet.read,"missing authenticated phase");
                    delays.append((packet.delivered-packet.start)/1000);
                    if (packet.saved) saved.append((packet.saved-packet.start)/1000);
                    else ++unconfirmed;
                    reads.append((packet.read-packet.start)/1000);
                    ++opened; ++delivered; ++read;
                }
                sent+=count;
            }
            const auto verify=clock.elapsed();
            for (int i=0;i<count;++i) {
                for (const auto &peer : {clients[(i+1)%count].account,clients[(i+count-1)%count].account}) {
                    auto page=clients[i].call([&](Messenger &wire){return wire.historyPage(peer,0);});
                    ensure(!page.contains("error") && !page.value("rows").toList().isEmpty(),"protected history");
                }
            }
            history+=clock.elapsed()-verify;
            if (!duration || clock.elapsed()-begin<qint64(duration)*1000) {
                const int peer=int(random()%count), from=(peer+count-1)%count;
                auto &client=clients[peer];
                const auto before=client.stopped;
                client.post([](Messenger &wire){wire.logout();});
                await([&]{return client.stopped==before+1;},"offline logout");
                const auto id=submit(from,peer,-2-offline);
                await([&]{return receive(id,&Sample::saved);},"offline saved");
                ensure(!receive(id,&Sample::opened),"offline delivered early");
                login(client,false); ++reconnects;
                await([&]{return receive(id,&Sample::delivered);},"offline recovery");
                client.post([peer=clients[from].account](Messenger &wire){wire.historySeen(peer);});
                await([&]{return receive(id,&Sample::read);},"offline read");
                samples.remove(id); ++offline;
                if (offline%8==0) {
                    snapshots.append(resources(DWORD(server.processId())));
                    QList<int> before;
                    for (const auto &c : clients) before.append(c.online);
                    server.kill();
                    ensure(server.waitForFinished(),"server stop");
                    start();
                    for (int i=0;i<count;++i)
                        await([&]{return clients[i].online==before[i]+1;},"server restart resume");
                    ++restarts;
                }
            }
        } while (duration && clock.elapsed()-begin<qint64(duration)*1000);
        const auto ended=clock.elapsed();
        for (auto &client : clients)
            ensure(client.call([](Messenger &wire){return wire.pendingMessages().isEmpty();}),"pending ciphertext");
        const auto report=QJsonObject{{"clients",count},{"sent",sent},{"opened",opened},{"delivered",delivered},
            {"read",read},{"stored_unconfirmed",unconfirmed},{"duplicates",duplicates},{"lost",sent-delivered},{"login_ms",logged-logins},
            {"sessions_ms",established-first},{"stable_ms",stable},{"read_phase_ms",receiptPhase},
            {"history_check_ms",history},{"total_ms",ended-begin},{"offline",offline},{"reconnects",reconnects},
            {"server_restarts",restarts},{"p50_us",percentile(delays,50)},{"p95_us",percentile(delays,95)},
            {"p99_us",percentile(delays,99)},{"stored_p95_us",percentile(saved,95)},{"read_p95_us",percentile(reads,95)},
            {"client",resources(GetCurrentProcessId())},{"server",resources(DWORD(server.processId()))},
            {"prior_servers",snapshots}};
        std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
        server.terminate();
        if (!server.waitForFinished(3000)) {server.kill(); server.waitForFinished();}
        return duplicates || unconfirmed ? 3 : 0;
    } catch (const std::exception &error) {
        std::fprintf(stderr,"account-load clients=%d elapsed_ms=%lld failure=%s\n",count,
                     static_cast<long long>(clock.elapsed()),error.what());
        if (server.state()!=QProcess::NotRunning) {server.kill(); server.waitForFinished();}
        return 1;
    }
}
