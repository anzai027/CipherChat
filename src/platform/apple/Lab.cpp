#ifndef CIPHERCHAT_SIMULATOR
#error Simulator checks must stay out of device builds
#endif
#include "accounts.h"
#include "blobstore.h"
#include "groupledger.h"
#include "guard.h"
#include "panel.h"
#include "phone.h"
#include "secure.h"
#include "spool.h"
#include "vault.h"
#include <QPointer>
#include <utility>
#include "apple.h"
#include <QCoreApplication>
#include <QDir>
#include <QSaveFile>
#include <QAbstractEventDispatcher>
#include <QStandardPaths>

namespace {
QString folder() {
#ifdef Q_OS_WIN
    return qEnvironmentVariable("CIPHERCHAT_LOCALCHECK")+"/";
#else
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+"/Checks/";
#endif
}

QString address() {
#ifdef Q_OS_WIN
    // Android 实验服的证书包含 localhost 和模拟器网关。
    if (qEnvironmentVariable("CIPHERCHAT_CASE")=="phone-desktop") return "localhost";
#endif
    return "127.0.0.1";
}

QByteArray read(const QString &name) {
    QFile file(folder()+name);
    return file.open(QIODevice::ReadOnly) ? file.read(1024*1024) : QByteArray{};
}
void write(const QString &name,const QByteArray &bytes) {
    QSaveFile file(folder()+name);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        qFatal("check output failed");
}
QByteArray hash(const QByteArray &data) {
    return QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
}

// 两个测试根证书轮换，原身份只能跟随原地址和原证书。
bool migration(const QString &root) {
    QTemporaryDir work(root+"/trial-XXXXXX");
    if (!work.isValid()) return false;
    const auto base=work.path();
    const auto old=base+"/profiles/"+QString::fromLatin1(hash("2/127.0.0.1/18443"));
    if (!QDir().mkpath(old) || !QDir().mkpath(base+"/trust")) return false;
    const auto file=old+"/device.vault";
    {
        Vault device(file);
        if (device.save("retained")!=Vault::Status::Ok) return false;
    }
    auto install=[&](const QString &name) {
        const auto ca=QSslCertificate(read(name)).toPem();
        const auto id=QString::fromLatin1(hash(ca));
        QFile pem(base+"/trust/"+id+".pem");
        if (ca.isEmpty() || !pem.open(QIODevice::WriteOnly|QIODevice::NewOnly) || pem.write(ca)!=ca.size()) return QString{};
        return id;
    };
    const auto a=install("ca.pem"),b=install("other.pem");
    if (a.isEmpty() || b.isEmpty() || a==b) return false;
    Guard guard(base+"/privacy.vault");
    auto use=[&](const QString &id,int port) {
        QSettings config(base+"/phone.ini",QSettings::IniFormat);
        config.setValue("mode",2);
        config.setValue("host","127.0.0.1");
        config.setValue("port",port);
        config.setValue("certificate",id);
        config.sync();
        Phone phone(base,guard);
        return phone.prepare() && !phone.prints().at(2).isEmpty() ? phone.profile() : QString{};
    };
    if (use(a,18443)!=old) return false;
    const auto other=use(b,18443),port=use(a,18444);
    if (other.isEmpty() || other==old || port.isEmpty() || port==old || use(a,18443)!=old) return false;
    QByteArray value;
    Vault original(file);
    if (original.load(value)!=Vault::Status::Ok || value!="retained") return false;
    QFile seal(base+"/binding.vault");
    if (!seal.open(QIODevice::WriteOnly|QIODevice::Truncate) || seal.write("changed")!=7) return false;
    seal.close();
    return use(a,18443).isEmpty();
}

class Service final : public QObject {
public:
    explicit Service(const QString &root) : db(root+"accounts.sqlite"),accounts(db),spool(db),
        groups(db),blobs(root),router(db,&accounts,&spool,&groups,&blobs),server(&router) {}
    QString db;
    Accounts accounts;
    Spool spool;
    GroupLedger groups;
    BlobStore blobs;
    SecureRouter router;
    ChatServer server;
};

QVariantMap find(Panel *panel,QString body) {
    auto *rows=panel->messages();
    for (int i=0;i<rows->rowCount();++i) {
        const auto row=rows->data(rows->index(i),Qt::UserRole).toMap();
        if (row.value("body")==body) return row;
    }
    return {};
}
}

void checkpoint(const QByteArray &step) {
    if (!qEnvironmentVariableIsSet("CIPHERCHAT_CASE")) return;
    if (!QDir().mkpath(folder())) return;
    QFile output(folder()+"progress");
    if (output.open(QIODevice::Append)) output.write(step+'\n');
}

bool Apple::validate(const QString &root) {
    if (!qEnvironmentVariableIsSet("CIPHERCHAT_CASE")) return true;
    if (!QDir().mkpath(folder())) return false;
    if (!migration(root)) { write("failed","profile"); return false; }
#ifdef Q_OS_IOS
    {
        QTemporaryDir old(root+"/partial-XXXXXX");
        QFile binding(old.filePath("binding.vault"));
        if (!old.isValid() || !binding.open(QIODevice::WriteOnly|QIODevice::NewOnly) || binding.write("test")!=4)
            return false;
        binding.close();
        if (Apple::prepare(old.path()) || QFileInfo::exists(old.filePath("install.vault"))) {
            write("failed","partial install");
            return false;
        }
        checkpoint("Refused partial install without creating marker");
    }
#endif
    write("binding","ok");
    const auto prefix=root+"/checks";
    if (!QDir().mkpath(prefix)) return false;
    const auto id=QStringLiteral("baeedf12-abbc-4889-a553-6b1ab37895e4");
    const auto text=QStringLiteral("加密历史重启验证");
    const bool second=qEnvironmentVariable("CIPHERCHAT_CASE").endsWith("-upgrade");
#ifdef Q_OS_IOS
    if (second) {
        if (!Apple::keycheck(root)) { write("failed","Keychain regression"); return false; }
        checkpoint("Keychain hidden and restored");
    }
#endif
    Device device(prefix+"/device.vault");
    if (!device.ready() || !device.identity().ok()) { write("failed","identity"); return false; }
    const auto digest=hash(device.identity().data);
    History history(prefix+"/history.sqlite",device.address().account);
    if (!history.ready()) { write("failed","sqlite"); return false; }
    if (second) {
        if (digest!=read("identity") || history.page(id,0).value("rows").toList().value(0).toMap().value("body")!=text) {
            write("failed","restore"); return false;
        }
    } else {
        if (!history.put(id,QUuid::createUuid().toString(QUuid::WithoutBraces),true,text)) {
            write("failed","history"); return false;
        }
        write("identity",digest);
        Vault vault(prefix+"/test.vault");
        QByteArray plain;
        if (vault.save(text.toUtf8())!=Vault::Status::Ok || vault.load(plain)!=Vault::Status::Ok ||
            plain!=text.toUtf8()) { write("failed","vault"); return false; }
        QFile test(prefix+"/test.vault");
        if (!test.open(QIODevice::ReadWrite) || test.readAll().contains(text.toUtf8()) || !test.seek(1) ||
            test.write("tamper",6)!=6) return false;
        test.close();
        if (vault.load(plain)!=Vault::Status::Invalid || !plain.isEmpty()) {
            write("failed","tamper"); return false;
        }
    }
    write(second ? "restored" : "storage","ok");
    return true;
}

void Apple::observe(Panel *panel,Phone *phone,Guard *gate) {
    if (!qEnvironmentVariableIsSet("CIPHERCHAT_CASE") || !panel) return;
    auto *window=panel;
    QObject::connect(gate,&Guard::switched,window,[gate] {
        if (gate->locked()) write("locked","yes");
    });
    QObject::connect(phone,&Phone::reload,window,[] { write("configured","yes"); });
    QObject::connect(phone,&Phone::tested,window,[](bool ok,const QString &issue) {
        // 只保留错误类别，不能把地址、证书或服务端原文带入日志。
        if (ok) return write("verified","yes");
        if (issue.startsWith("连接超时")) return write("failed","probe timeout");
        if (issue.startsWith("对端在")) return write("failed","probe peer closed");
        if (issue.startsWith("未能完成")) return write("failed","probe handshake");
        if (issue.contains("证书")) return write("failed","probe verification");
        write("failed","probe transport");
    });
    const auto role=qEnvironmentVariable("CIPHERCHAT_CASE").section('-',0,0);
    static QPointer<Service> local;
    if (QFileInfo::exists(folder()+"server.key") && !local) {
        auto *service=new Service(folder());
        local=service;
        service->setParent(QThread::currentThread()->eventDispatcher());
        const auto port=read("port").toUShort();
        if (!service->router.ready() ||
            !service->server.start(folder()+"server.pem",folder()+"server.key",port).isEmpty()) {
            write("failed","server");
            return;
        }
        write("port",QByteArray::number(service->server.port()));
    }
#ifdef Q_OS_WIN
    const auto root=folder()+"checks/";
#else
    const auto root=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/checks/";
#endif
    // 测试伙伴各有独立的设备、历史和真实 TLS 连接。
    auto *peers=new QObject(panel);
    const auto theme=QSettings(phone->profile()+"/device.vault.connection.ini",QSettings::IniFormat)
        .value("mobile/theme",0).toInt();
    auto *timer=new QTimer(panel);
    QObject::connect(timer,&QTimer::timeout,window,[=,seq=0,expected=QString{},last=QByteArray{},pin=QString{},
        other=QPointer<Panel>{},label=QString{},delayed=QString{},held=false]() mutable {

        const auto order=QJsonDocument::fromJson(read("order")).object();
        if (order.value("id").toInt()>seq) {
            if (!QFile::remove(folder()+"order")) return;
            seq=order.value("id").toInt();
            const auto op=order.value("op").toString(),arg=order.value("arg").toString();
            if (op=="companion") {
                label=arg.section('/',0,0);
                if (!QStringList{"robin","sable","leaf","bruno","indigo","kevin","vale","ava"}.contains(label))
                    return write("failed","unknown peer");
                other=peers->findChild<Panel *>(label);
                if (!other) {
                    const auto base=root+"peer-"+label;
                    if (!QDir().mkpath(base)) return write("failed","peer folder");
                    other=new Panel(base+"/device.vault",true,base);
                    other->setParent(peers);
                    other->setObjectName(label);
                    other->setReading(false);
                    Vault login(base+"/pass.vault");
                    QByteArray secret;
                    auto status=login.load(secret);
                    const bool create=status==Vault::Status::Missing;
                    if (create) {
                        secret=QUuid::createUuid().toByteArray();
                        if (login.save(secret)!=Vault::Status::Ok) return write("failed","peer save");
                    } else if (status!=Vault::Status::Ok) return write("failed","peer load");
                    other->loginAccount("127.0.0.1",phone->port(),folder()+"ca.pem",
                        arg.section('/',1),label,QString::fromLatin1(secret),create);
                    secret.fill(0);
                }
            } else if (op.startsWith("peer.") && other) {
                const auto cmd=op.mid(5);
                if (cmd=="request" || cmd=="accept") other->relate(arg,cmd);
                else if (cmd=="select") other->select(arg);
                else if (cmd=="identity") other->accept();
                else if (cmd=="verify") other->verify(other->property("number").toString());
                else if (cmd=="card" && qEnvironmentVariable("CIPHERCHAT_CASE")=="phone-identity") {
                    const auto account=other->property("peer").toString();
                    const auto digits=other->property("number").toString();
                    if (account.isEmpty() || digits.size()!=60 || QFile::exists(folder()+"partner-code.png"))
                        return write("failed","unexpected card request");
                    // 仅使用独立测试伙伴自行生成的图片。
                    QObject::connect(other.data(),&Panel::codeReady,window,
                        [account,digits](const QString &peer,const QString &number,const QString &image) {
                            if (account!=peer || digits!=number || !image.startsWith("data:image/png;base64,") ||
                                image.size()>128*1024) return write("failed","card unavailable");
                            const auto bytes=QByteArray::fromBase64(image.section(',',1).toLatin1(),
                                QByteArray::AbortOnBase64DecodingErrors);
                            if (!bytes.startsWith("\x89PNG\r\n\x1a\n")) return write("failed","card encoding");
                            write("partner-code.png",bytes);
                        },Qt::SingleShotConnection);
                    other->fingerprint(account,digits);
                }
                else if (cmd=="reading") other->setReading(arg=="on");
                else if (cmd=="room") other->selectGroup(arg);
                else if (cmd=="join") other->groupAction("accept");
                else if (cmd=="leave") other->groupAction("leave");
                else if (cmd=="expect") expected=arg;
                else if (cmd=="send") {
                    expected=arg;
                    const auto accepted=other->send(arg);
                    if (!accepted && !other->submitting()) return write("failed","peer send");
                } else if (cmd=="file" && (arg=="badge.png" || arg=="kit.bin")) {
                    const auto file=root+arg;
                    if (!QFile::copy(folder()+arg,file)) return write("failed","attachment source");
                    other->sendFile(QUrl::fromLocalFile(file));
                } else if (cmd=="download") {
                    other->saveFile(find(other,arg).value("id").toString(),QUrl::fromLocalFile(root+"received-"+arg));
                } else return write("failed","peer operation");
            } else if (op=="configure") {
                if (!phone->trust(folder()+"ca.pem") || phone->prints().value(2).isEmpty())
                    return write("failed","root import");
                phone->configure(2,address(),arg.toInt());
                return;
            }
            else if (op=="stage") {
                if (phone->host()!=address() || !phone->trust(folder()+"other.pem") || !phone->selectedRoot())
                    return write("failed","staged certificate");
            }
            else if (op=="probe") phone->probe();
            else if (op=="login" || op=="restore") {
                // 仅模拟器测试账号在升级后复用随机口令。
                Vault login(root+"test-account.vault");
                QByteArray password;
                if (op=="login") {
                    password=QUuid::createUuid().toByteArray();
                    if (login.save(password)!=Vault::Status::Ok) return write("failed","save login");
                } else if (login.load(password)!=Vault::Status::Ok) return write("failed","restore login");
                if (phone->host()!=address() || phone->port()!=arg.toInt()) return write("failed","saved server");
                phone->login(role,QString::fromLatin1(password),role=="phone" ? "林夏" : "周然",op=="login" ? 1 : 0,{});
                password.fill(0);
            } else if (op=="request" || op=="accept" || op=="remove") panel->relate(arg,op);
            else if (op=="peer" || op=="room") {
                if (op=="room") panel->selectGroup(arg); else panel->select(arg);
            } else if (op=="identity") panel->accept();
            else if (op=="verify") panel->verify(panel->property("number").toString());
            else if (op=="send") {
                if (panel->property("groupSelected").toBool()) {
                    QObject::connect(panel,&Panel::groupSent,window,[](QString,QString,bool ok){
                        if (!ok) write("failed","group send");
                    },Qt::SingleShotConnection);
                    panel->send(arg);
                } else if (!panel->send(arg)) write("failed","send");
            } else if (op=="expect") expected=arg;
#ifdef Q_OS_IOS
            else if (op=="offer") {
                if (!Apple::sample(phone,folder())) return write("failed","provider unavailable");
            }
#endif
            else if (op=="file") {
                if (!QFile::copy(folder()+arg,root+arg)) write("failed","input");
                panel->sendFile(QUrl::fromLocalFile(root+arg));
            } else if (op=="download") {
                panel->saveFile(find(panel,arg).value("id").toString(),QUrl::fromLocalFile(root+"received-"+arg));
            } else if (op=="create") panel->createGroup("周末徒步",{},{arg});
            else if (op=="join") panel->groupAction("accept");
            else if (op=="leave") panel->groupAction("leave");

            else if (op=="audit") panel->audit();
            else if (op=="secure") {
                pin=QUuid::createUuid().toString();
                QFile::remove(folder()+"locked");
                if (!gate->configure({},pin,0,false)) write("failed","enable lock");
            } else if (op=="lock") gate->lock();
            else if (op=="unlock") {
                if (pin.isEmpty() || gate->unlock(pin+"x") || !gate->locked() || !gate->unlock(pin) ||
                    !gate->configure(pin,{},0,true)) write("failed","unlock");
                pin.fill(QChar::Null);
                pin.clear();
            }

            else if (op=="pin") panel->configure("p/"+arg,true,false);
            else if (op=="mute") panel->configure("p/"+arg,false,true);
            else if (op=="reading") panel->setReading(arg=="on");
            else if (op=="onpage" && other && !arg.isEmpty() &&
                     qEnvironmentVariable("CIPHERCHAT_CASE")=="tablet-speed-upgrade") {
                delayed=arg;
                held=false;
            }
            else if (op=="older") panel->olderHistory();
            else if (op=="latest") panel->latestHistory();
            else if (op=="search") panel->searchHistory(arg,false);
            else if (op=="quote") panel->quoteMessage(find(panel,arg).value("id").toString(),arg);
            else if (op=="path") phone->network(arg=="ready");
            else write("failed","operation");
        }
        if (other && !delayed.isEmpty() && panel->messages()->rowCount()>=120 &&
            !panel->isReading() && !panel->detached() && panel->property("peer")==
            other->property("profile").toMap().value("account")) {
            expected=std::exchange(delayed,QString{});
            if (!other->send(expected)) return write("failed","page send");
        }
        const auto row=panel->groups().value(0).toMap();
        const auto number=panel->property("number").toString();
        const auto security=panel->property("security").toMap();
        const auto current=panel->property("profile").toMap();
        const auto found=find(panel,expected);
        QJsonObject result{
            {"pid",QCoreApplication::applicationPid()},{"configured",!phone->host().isEmpty()},
            {"locked",gate->locked()},{"enabled",gate->enabled()},{"seq",seq},
            {"count",panel->messages()->rowCount()},{"mark",found.value("mark").toString()},
            {"state",panel->property("state").toString()},{"id",current.value("account").toString()},
            {"listed",panel->conversations()->rowCount()},
            {"requests",int(panel->property("requests").toList().size())},{"friends",int(panel->groupFriends().size())},
            {"trust",panel->property("trust").toString()},{"number",number.isEmpty() ? QString{} : QString::fromLatin1(hash(number.toUtf8()))},
            {"peer",panel->property("peer").toString()},{"found",!expected.isEmpty() && !found.isEmpty()},
            {"busy",panel->property("fileBusy").toBool()},{"room",row.value("room").toString()},
            {"invited",row.value("invited").toBool()},{"joined",row.value("joined").toBool()},
            {"send",panel->group().value("canSend").toBool()},{"page",window->property("page").toString()},
            {"tls",security.value("tls").toBool()},{"certificate",security.value("certificate").toBool()},
            {"notice",panel->property("notice").toString()}};
        if (other) {
            const auto value=other->property("number").toString();
            const auto item=find(other,expected);
            result["partner"]=other->property("profile").toMap().value("account").toString();
            result["other"]=other->property("state").toString();
            result["people"]=int(other->groupFriends().size());
            result["otherRequests"]=int(other->property("requests").toList().size());
            if (qEnvironmentVariable("CIPHERCHAT_CASE")=="phone-profile-upgrade") {
                const auto card=other->groupFriends().value(0).toMap();
                const auto changed=[](const QVariantMap &record) {
                    return record.value("name")==QStringLiteral("林夏7") && record.value("avatar")=="L";
                };
                result["edited"]=changed(current) && current.value("bio")=="Lake";
                result["shared"]=changed(card) && card.value("account")==current.value("account");
            }
            result["otherRoom"]=other->groups().value(0).toMap().value("room").toString();
            result["otherReady"]=other->group().value("canSend").toBool();
            if (qEnvironmentVariable("CIPHERCHAT_CASE")=="phone-roster") {
                const auto group=panel->group();
                const auto remote=other->group();
                result["members"]=int(group.value("members").toList().size());
                result["owner"]=group.value("role")=="owner";
                result["edited"]=group.value("avatar")=="N" && remote.value("avatar")=="N" &&
                    group.value("name")=="Lake204" && remote.value("name")=="Lake204";
                result["left"]=!remote.isEmpty() && !remote.value("joined").toBool() &&
                    !remote.value("invited").toBool();
            }
            result["otherBusy"]=other->property("fileBusy").toBool();
            result["otherFound"]=!expected.isEmpty() && !item.isEmpty();
            result["otherMark"]=item.value("mark").toString();
            result["otherTrust"]=other->property("trust").toString();
            result["otherNumber"]=value.isEmpty() ? QString{} : QString::fromLatin1(hash(value.toUtf8()));
        }
        if (other && delayed.isEmpty() && panel->messages()->rowCount()>120 &&
            !panel->isReading() && result.value("otherMark").toString()=="double" && !found.isEmpty()) held=true;
        result["armed"]=!delayed.isEmpty();
        result["held"]=held;
        result["reading"]=panel->property("reading").toBool();
        int copies=0;
        auto *rows=panel->messages();
        if (!expected.isEmpty()) {
            for (int i=0;i<rows->rowCount();++i) {
                if (rows->data(rows->index(i),Qt::UserRole).toMap().value("body")==expected) ++copies;
            }
        }
        result["copies"]=copies;
        result["theme"]=theme;
#ifdef Q_OS_IOS
        const QDir scratch(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/scratch");
        result["jobs"]=int(scratch.entryList({"job-??????"},QDir::Dirs|QDir::NoSymLinks).size());
        result["pending"]=int(phone->selection().size());
        result["working"]=phone->busy();
#endif
        result["provisional"]=phone->selectedRoot();
        result["more"]=panel->property("older").toBool();
        result["looking"]=panel->property("looking").toBool();
        result["searched"]=panel->keyword()==QStringLiteral("书签");
        result["searchFailed"]=panel->property("searchFailed").toBool();
        result["matches"]=int(panel->property("matches").toList().size());
        result["quote"]=!found.value("reply").toString().isEmpty();
        if (expected=="trail.txt" || expected=="lake.png" || expected=="kit.bin" || expected=="badge.png") {
            QFile file(root+"received-"+expected);
            if (file.open(QIODevice::ReadOnly)) result.insert("digest",QString::fromLatin1(hash(file.readAll())));
        }
        const auto bytes=QJsonDocument(result).toJson(QJsonDocument::Compact);
        if (bytes!=last) {
#ifdef Q_OS_WIN
            // Windows 下正在读取的文件不能被原子替换。
            static quint64 serial=0;
            const auto name=QStringLiteral("result-%1-%2.json").arg(QCoreApplication::applicationPid())
                .arg(++serial,8,10,QLatin1Char('0'));
            write(name,bytes);
#else
            write("result",bytes);
#endif
            last=bytes;
        }
    });
    timer->start(120);
}
