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
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickItem>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
QString folder() {
#ifdef Q_OS_WIN
    return qEnvironmentVariable("CIPHERCHAT_LOCALCHECK")+"/";
#else
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+"/Checks/";
#endif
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

bool validate(const QString &root) {
    if (!qEnvironmentVariableIsSet("CIPHERCHAT_CASE")) return true;
    if (!QDir().mkpath(folder())) return false;
    if (!migration(root)) { write("failed","profile"); return false; }
    write("binding","ok");
    const auto prefix=root+"/checks";
    if (!QDir().mkpath(prefix)) return false;
    const auto id=QStringLiteral("baeedf12-abbc-4889-a553-6b1ab37895e4");
    const auto text=QStringLiteral("加密历史重启验证");
    const bool second=qEnvironmentVariable("CIPHERCHAT_CASE").endsWith("-upgrade");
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

void inspect(QQmlApplicationEngine &engine,Panel *panel,Phone *phone) {
    if (!qEnvironmentVariableIsSet("CIPHERCHAT_CASE") || !panel) return;
    auto *window=qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return;
    auto *gate=qobject_cast<Guard *>(engine.rootContext()->contextProperty("guard").value<QObject *>());
    if (!gate) return write("failed","lock context");
    QObject::connect(gate,&Guard::switched,window,[gate] {
        if (gate->locked()) write("locked","yes");
    });
    QObject::connect(phone,&Phone::reload,window,[] { write("configured","yes"); });
    QObject::connect(phone,&Phone::tested,window,[](bool ok,const QString &) {
        write(ok ? "verified" : "failed",ok ? "yes" : "connection test");
    });
    const auto role=qEnvironmentVariable("CIPHERCHAT_CASE").section('-',0,0);
    static QPointer<Service> local;
    if (role=="tablet" && !local) {
        auto *service=new Service(folder());
        local=service;
        service->setParent(qApp);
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
    auto *timer=new QTimer(&engine);
    QObject::connect(timer,&QTimer::timeout,window,[=,seq=0,expected=QString{},last=QByteArray{},pin=QString{}]() mutable {
        if (!window->isExposed()) return;
        const auto order=QJsonDocument::fromJson(read("order")).object();
        if (order.value("id").toInt()>seq) {
            if (!QFile::remove(folder()+"order")) return;
            seq=order.value("id").toInt();
            const auto op=order.value("op").toString(),arg=order.value("arg").toString();
            if (op=="configure") {
                if (!phone->trust(folder()+"ca.pem") || phone->prints().value(2).isEmpty())
                    return write("failed","root import");
                phone->configure(2,"127.0.0.1",arg.toInt());
                return;
            }
            if (op=="probe") phone->probe();
            else if (op=="login" || op=="restore") {
                // 仅模拟器测试账号在升级后复用随机口令。
                Vault login(root+"test-account.vault");
                QByteArray password;
                if (op=="login") {
                    password=QUuid::createUuid().toByteArray();
                    if (login.save(password)!=Vault::Status::Ok) return write("failed","save login");
                } else if (login.load(password)!=Vault::Status::Ok) return write("failed","restore login");
                if (phone->host()!="127.0.0.1" || phone->port()!=arg.toInt()) return write("failed","saved server");
                phone->login(role,QString::fromLatin1(password),role=="phone" ? "林夏" : "周然",op=="login" ? 1 : 0,{});
                password.fill(0);
            } else if (op=="request" || op=="accept" || op=="remove") panel->relate(arg,op);
            else if (op=="peer" || op=="room") {
                QMetaObject::invokeMethod(window,"talk",Q_ARG(QVariant,QVariant(arg)),Q_ARG(QVariant,QVariant(op=="room")));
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
            else if (op=="file") {
                if (!QFile::copy(folder()+arg,root+arg)) write("failed","input");
                panel->sendFile(QUrl::fromLocalFile(root+arg));
            } else if (op=="download") {
                panel->saveFile(find(panel,arg).value("id").toString(),QUrl::fromLocalFile(root+"received-"+arg));
            } else if (op=="create") panel->createGroup("周末徒步","山",{arg});
            else if (op=="join") panel->groupAction("accept");
            else if (op=="leave") panel->groupAction("leave");
            else if (op=="home") QMetaObject::invokeMethod(window,"home",Q_ARG(QVariant,QVariant("chats")));
            else if (op=="page") QMetaObject::invokeMethod(window,"navigate",Q_ARG(QVariant,QVariant(arg)));
            else if (op=="theme") {
                if (auto *prefs=window->property("prefs").value<QObject*>()) prefs->setProperty("theme",arg.toInt());
                else write("failed","theme");
            }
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
            else if (op=="scope") {
                if (!window->setProperty("scope",arg)) write("failed","folder");
            }
            else if (op=="path") phone->network(arg=="ready");
            else if (op=="draft" || op=="checkDraft") {
                auto *room=window->findChild<QQuickItem *>("mobileRoom");
                QQuickItem *editor=nullptr;
                if (room) for (auto *item:room->findChildren<QQuickItem *>()) {
                    if (item->isVisible() && item->property("placeholderText").toString()=="输入消息") {
                        editor=item;
                        break;
                    }
                }
                if (!editor) return write("failed","missing composer");
                if (op=="draft" && !editor->setProperty("text",arg)) return write("failed","text input");
                if (editor->property("text").toString()!=arg) return write("failed","unexpected draft");
            }
            else write("failed","operation");
        }
        const auto row=panel->groups().value(0).toMap();
        const auto number=panel->property("number").toString();
        const auto security=panel->property("security").toMap();
        const auto current=panel->property("profile").toMap();
        const auto visible=[window](const QString &name) {
            const auto *item=window->findChild<QQuickItem *>(name);
            return item && item->isVisible() && item->width()>0 && item->height()>0;
        };
        const auto *room=window->findChild<QQuickItem *>("mobileRoom");
        auto *stream=window->findChild<QQuickItem *>("mobileMessages");
        QQuickItem *lastRow=nullptr;
        // 直接检查最后一条消息是否完整落在可见区域内。
        const int count=stream ? stream->property("count").toInt() : 0;
        if (count && stream->isVisible() && panel->property("groupSelected").toBool())
            QMetaObject::invokeMethod(stream,"itemAtIndex",Qt::DirectConnection,
                                      Q_RETURN_ARG(QQuickItem *,lastRow),Q_ARG(int,count-1));
        const auto bounds=lastRow ? lastRow->mapRectToItem(stream,lastRow->boundingRect()) : QRectF{};
        const int pixels=stream ? qRound(stream->height()) : 0;
        QJsonObject result{{"bottom",lastRow && lastRow->isVisible() && lastRow->opacity()>0 &&
                            bounds.height()>0 && qRound(bounds.top())>=0 && qRound(bounds.bottom())<=pixels},
            {"top",qRound(bounds.top())},{"edge",qRound(bounds.bottom())},{"viewport",pixels},
            {"end",stream && stream->property("atYEnd").toBool()},
            {"archived",window->property("archived").toBool()},
            {"writable",room && room->property("writable").toBool()},{"pid",QCoreApplication::applicationPid()},{"configured",!phone->host().isEmpty()},
            {"locked",gate->locked()},{"enabled",gate->enabled()},
            {"lockView",visible("mobileUnlock")},{"roomView",visible("mobileRoom")},{"inboxView",visible("mobileInbox")},
            {"detailsView",visible("mobileDetails")},{"seq",seq},{"wide",window->property("wide").toBool()},
            {"width",window->width()},{"height",window->height()},
            {"state",panel->property("state").toString()},{"id",current.value("account").toString()},
            {"listed",panel->conversations()->rowCount()},
            {"requests",int(panel->property("requests").toList().size())},{"friends",int(panel->groupFriends().size())},
            {"trust",panel->property("trust").toString()},{"number",number.isEmpty() ? QString{} : QString::fromLatin1(hash(number.toUtf8()))},
            {"peer",panel->property("peer").toString()},{"found",!expected.isEmpty() && !find(panel,expected).isEmpty()},
            {"busy",panel->property("fileBusy").toBool()},{"room",row.value("room").toString()},
            {"invited",row.value("invited").toBool()},{"joined",row.value("joined").toBool()},
            {"send",panel->group().value("canSend").toBool()},{"page",window->property("page").toString()},
            {"tls",security.value("tls").toBool()},{"certificate",security.value("certificate").toBool()},
            {"notice",panel->property("notice").toString()}};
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
