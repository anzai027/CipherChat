#include "messenger.h"
#include <cstdio>
#include <memory>
#include <vector>

struct Peer {
    QThread thread;
    QObject *worker = new QObject;
    ChatClient *tls = nullptr;
    Messenger *signal = nullptr;
    Peer() {
        worker->moveToThread(&thread);
        QObject::connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
        thread.start();
    }
    ~Peer() { thread.quit(); thread.wait(); }
    QString id;
    int listed = 0;
};
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.size()!=6) return 1;
    const bool secure=args[1]=="signal";
    const int count=args[2].toInt(), port=args[3].toInt();
    const auto host=qEnvironmentVariable("CIPHERCHAT_BENCH_HOST","localhost");
    if (count<2 || count>100 || port<1 || port>65535) return 1;
    QTemporaryDir folder;
    if (!folder.isValid()) return 1;
    std::vector<Peer> peers(count);
    QString failure;
    int online=0, ack=0, received=0, duplicates=0, sent=0, decrypted=0;
    QSet<QString> receipts, arrivals;
    QHash<QString,QString> outstanding;
    QList<qint64> samples;
    QMap<QString,qint64> starts;
    QElapsedTimer clock;
    clock.start();
    auto wait=[&](auto done,int ms) {
        QDeadlineTimer deadline(ms);
        while (!done() && failure.isEmpty() && !deadline.hasExpired())
            { QCoreApplication::processEvents(QEventLoop::AllEvents,5); QThread::msleep(1); }
        return done() && failure.isEmpty();
    };
    auto payload=[](int peer,int seq) {
        auto bytes=QString("%1/%2 中文 English 🙂\n").arg(peer).arg(seq).toUtf8();
        return QString::fromUtf8(bytes.leftJustified(1024,'x'));
    };
    for (int i=0;i<count;++i) {
        auto &p=peers[i];
        QString name="user"+QString::number(i);
        auto collect=[&,i](QString from,QString text) {
            auto label=text.section(' ',0,0);
            const int prev=(i+count-1)%count, seq=label.section('/',1,1).toInt();
            if (from!=peers[prev].id || !starts.contains(label) || text!=payload(prev,seq)) { failure="payload"; return; }
            if (arrivals.contains(label)) ++duplicates;
            else { arrivals.insert(label); ++received; samples.append(clock.nsecsElapsed()-starts.value(label)); }
        };
        auto confirm=[&,i](QString id,bool ok,QString why) {
            auto key=QString::number(i)+"/"+id;
            if (!ok || !outstanding.contains(key)) { failure="ack:"+why; return; }
            if (receipts.contains(key)) ++duplicates;
            else { receipts.insert(key); ++ack; }
        };
        QMetaObject::invokeMethod(p.worker,[&,i,name,collect,confirm] {
        if (secure) {
            p.signal=new Messenger(folder.filePath(name));
            p.signal->setParent(p.worker);
            p.id=p.signal->address();
            QObject::connect(p.signal,&Messenger::online,&app,[&]{++online;});
            QObject::connect(p.signal,&Messenger::roster,&app,[&,i](QJsonArray list){peers[i].listed=list.size();});
            QObject::connect(p.signal,&Messenger::result,&app,confirm);
            QObject::connect(p.signal,&Messenger::received,&app,collect);
            QObject::connect(p.signal,&Messenger::stopped,&app,[&](QString why){failure="disconnect:"+why;});
            QObject::connect(p.signal,&Messenger::notice,&app,[&](QString why){failure="signal:"+why;});
            QObject::connect(p.signal,&Messenger::delivered,&app,[&](QString){++decrypted;});
            p.signal->login(host,quint16(port),args[4],name);
        } else {
            p.tls=new ChatClient();
            p.tls->setParent(p.worker);
            p.id=name;
            QObject::connect(p.tls,&ChatClient::online,&app,[&]{++online;});
            QObject::connect(p.tls,&ChatClient::users,&app,[&,i](QStringList list){peers[i].listed=list.size()-1;});
            QObject::connect(p.tls,&ChatClient::result,&app,confirm);
            QObject::connect(p.tls,&ChatClient::received,&app,collect);
            QObject::connect(p.tls,&ChatClient::stopped,&app,[&](QString why){failure="disconnect:"+why;});
            p.tls->open(host,quint16(port),args[4],name);
        }
        },Qt::BlockingQueuedConnection);
        if (!wait([&]{return online==i+1;},10000)) break;
    }
    if (!wait([&]{return std::all_of(peers.begin(),peers.end(),[&](const Peer &p){return p.listed==count-1;});},10000))
        failure="roster:"+failure;
    if (secure && failure.isEmpty()) for (int i=0;i<count;++i) {
        QMetaObject::invokeMethod(peers[i].worker,[&,i]{
            for (int j : {(i+1)%count,(i+count-1)%count}) if (!peers[i].signal->accept(peers[j].id)) failure="trust";
        },Qt::BlockingQueuedConnection);
    }
    const auto start=clock.nsecsElapsed();
    qint64 warm=0;
    for (int seq=1;seq<=100 && failure.isEmpty();++seq) {
        for (int i=0;i<count;++i) {
            const auto &p=peers[i], &to=peers[(i+1)%count];
            const auto text=payload(i,seq), label=text.section(' ',0,0);
            starts.insert(label,clock.nsecsElapsed());
            const auto id=secure?QUuid::createUuid().toString(QUuid::WithoutBraces):QString::number(seq);
            QMetaObject::invokeMethod(p.worker,[&,i,target=to.id,text,id]{
                if (secure) peers[i].signal->send(target,text,id);
                else peers[i].tls->send(target,text);
            });
            outstanding.insert(QString::number(i)+"/"+id,label); ++sent;
        }
        if (!wait([&]{return ack==sent && received==sent && (!secure || decrypted==sent);},60000)) failure="delivery:"+failure;
        if (seq==1) warm=clock.nsecsElapsed()-start;
    }
    const auto elapsed=clock.nsecsElapsed()-start;
    auto summarize=[](QList<qint64> ns) {
        std::sort(ns.begin(),ns.end());
        QJsonObject values;
        if (!ns.empty()) for (int pct : {50,95,99}) values["p"+QString::number(pct)+"_ms"]=ns[(ns.size()*pct+99)/100-1]/1e6;
        return values;
    };
    QJsonObject out{{"mode",args[1]},{"clients",count},{"online",online},{"sent",sent},{"ack",ack},
                    {"received",received},{"authenticated_receipts",decrypted},{"duplicates",duplicates},{"loss",sent-received},{"error",failure},
                    {"seconds",elapsed/1e9},{"first",summarize(samples.sliced(0,qMin(qsizetype(count),samples.size())))},
                    {"first_seconds",warm/1e9},{"all",summarize(samples)},
                    {"established",summarize(samples.sliced(qMin(qsizetype(count),samples.size())))},
                    {"throughput",received*1e9/qMax(qint64(1),elapsed)}};
    QFile file(args[5]);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(out).toJson(QJsonDocument::Compact))<0) return 2;
    return failure.isEmpty() && !duplicates && received==count*100 ? 0 : 3;
}
