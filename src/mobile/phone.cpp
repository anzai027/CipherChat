#include "phone.h"
#include "guard.h"
#include "panel.h"
#include "attachment.h"
#include "privacy.h"
#include "vault.h"
#ifdef Q_OS_IOS
#include "apple.h"
#endif
#ifndef CIPHERCHAT_NATIVE
#include <QGuiApplication>
#else
#include <QCoreApplication>
#endif
#include <QPointer>
#include <QSaveFile>

namespace {
QByteArray digest(const QByteArray &data) {
    return QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
}

QByteArray rootCertificate(const QString &path) {
    if (path.isEmpty()) return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    auto bytes=file.read(1024*1024+1);
    if (bytes.size()>1024*1024 || bytes.contains("PRIVATE KEY")) return {};
    const auto roots=QSslCertificate::fromData(bytes);
    if (roots.size()!=1 || roots.first().isNull()) return {};
    const auto &cert=roots.first();
    if (bytes.replace("\r\n","\n").trimmed()!=cert.toPem().trimmed()) return {};
    for (const auto &ext:cert.extensions()) {
        if (ext.oid()=="2.5.29.19" && ext.value().toMap().value("ca").toBool()) return cert.toPem();
    }
    return {};
}

bool writeFile(const QString &path,const QByteArray &bytes) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit();
}

}

Phone::Phone(const QString &root,Guard &guard)
    : root(root),settings(root+"/phone.ini",QSettings::IniFormat),guard(guard) {
    attach();
#ifndef CIPHERCHAT_NATIVE
    connect(qGuiApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState state) {
        if (state==Qt::ApplicationActive) emit changed();
    });
#endif
    connect(&guard,&Guard::switched,this,[this] {
        if (this->guard.locked()) {
            dismiss();
            if (task=="preview" || task=="upload" || task=="download" || pending()) reset();
        } else if (!waiting.isEmpty()) {
            auto uri=std::exchange(waiting,{});
            selected(uri);
        }
    });
}

bool Phone::local() const { return QFile::exists(":/trust/local.pem"); }
int Phone::mode() const {
#ifdef Q_OS_IOS
    return 2;
#else
    return settings.value("mode",local() ? 0 : 2).toInt();
#endif
}
QString Phone::host() const {
    return mode()==0 ? "10.0.2.2" : mode()==1 ? Panel::azure() : settings.value("host").toString();
}
int Phone::port() const { return mode()==2 ? settings.value("port",18443).toInt() : 18443; }
QString Phone::certificate() const {
    if (mode()==0) return ":/trust/local.pem";
    if (mode()==1) return ":/trust/ca.pem";
    const auto id=settings.value("certificate").toString();
    if (id.size()!=64 || QByteArray::fromHex(id.toLatin1()).toHex()!=id.toLatin1()) return {};
    const auto file=root+"/trust/"+id+".pem";
    const auto bytes=rootCertificate(file);
    return !bytes.isEmpty() && digest(bytes)==id.toLatin1() ? file : QString{};
}
QString Phone::location(bool bound) const {
    auto key=QString::number(mode())+"/"+host().toLower()+"/"+QString::number(port());
    if (mode()==2 && bound) key+="/"+settings.value("certificate").toString();
    return root+"/profiles/"+QString::fromLatin1(digest(key.toUtf8()));
}

bool Phone::prepare() {
    if (guard.locked() || settings.status()!=QSettings::NoError) return false;
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
    if (settings.contains("certificate") && certificate().isEmpty()) return false;
#endif
    Vault binding(root+"/binding.vault");
    const auto status=binding.load(previous);
    if (status==Vault::Status::Missing) {
        if (settings.contains("bound")) return false;
        previous="none";
        // 旧版本的密钥绑定相对路径，只为升级前正在使用的连接保留原目录。
        if (mode()==2 && !host().isEmpty() && !certificate().isEmpty() &&
            QFile::exists(location(false)+"/device.vault") && !QFile::exists(location(true)+"/device.vault"))
            previous=QFileInfo(location(true)).fileName().toLatin1();
        if (binding.save(previous)!=Vault::Status::Ok) return false;
    } else if (status!=Vault::Status::Ok) return false;
    if (previous!="none" && (previous.size()!=64 || QByteArray::fromHex(previous).toHex()!=previous)) return false;
    if (!settings.contains("bound")) {
        settings.setValue("bound",true);
        settings.sync();
    }
    return settings.status()==QSettings::NoError;
}

QString Phone::profile() const {
    const auto path=location(true);
    if (mode()==2 && previous==QFileInfo(path).fileName().toLatin1()) return location(false);
    return path;
}
QString Phone::username() const {
    return settings.value("users/"+QFileInfo(profile()).fileName()).toString();
}
QStringList Phone::prints() const {
    const auto fingerprint=[](const QString &path) {
        if (path.isEmpty()) return QString{};
        const auto cert=rootCertificate(path);
        if (cert.isEmpty()) return QString{};
        return QString::fromLatin1(QSslCertificate(cert).digest(QCryptographicHash::Sha256).toHex(':').toUpper());
    };
    const auto custom=chosen.isEmpty() && mode()==2 ? certificate() : chosen;
    return {fingerprint(":/trust/local.pem"),fingerprint(":/trust/ca.pem"),fingerprint(custom)};
}
void Phone::protect() { guard.lock(); }

void Phone::bind(Panel *client) {
    panel=client;
    panel->setProperty("notification",level());
    connect(panel,&Panel::transferFinished,this,&Phone::finish);
    connect(panel,&Panel::banner,this,[this](const QString &text) {
        if (guard.locked() || level()==3) return;
        alert(text);
    });
    connect(panel,&Panel::changed,this,[this] {
        const auto user=panel->property("profile").toMap().value("username").toString();
        if (!user.isEmpty() && user!=username()) settings.setValue("users/"+QFileInfo(profile()).fileName(),user);
        if (pending() && key!=panel->property("peer").toString()) reset();
        if (panel->property("state")=="offline" && busy() && task!="certificate" && task!="probe") reset();
    });
}

bool Phone::trust(const QString &source) {
    if (guard.locked() || !panel || panel->property("state")!="offline") return false;
    const auto bytes=rootCertificate(source);
    if (bytes.isEmpty() || !QDir().mkpath(root+"/trust")) return false;
    const auto file=root+"/trust/"+QString::fromLatin1(digest(bytes))+".pem";
    if (!writeFile(file,bytes)) return false;
    chosen=file;
    emit changed();
    return true;
}

void Phone::configure(int type,QString address,int number) {
    if (!panel || guard.locked() || panel->property("state")!="offline" || busy() || type<0 || type>2) return;
#ifdef Q_OS_IOS
    if (type!=2) return;
#endif
    if (type==0 && !local()) return emit toast("此版本未预置开发证书，请使用自定义连接");
    if (type==1 && (Panel::azure().isEmpty() || !QFile::exists(":/trust/ca.pem")))
        return emit toast("当前安装包没有预设远程服务器，请使用自定义连接");
    if (type==2) {
        const auto parts=panel->address(address);
        const int parsed=parts.value("port").toInt();
        if (parsed) number=parsed;
        if (parts.isEmpty() || number<1 || number>65535) return emit toast("请检查服务器地址和端口");
        QString cert=chosen;
        if (cert.isEmpty() && mode()==2) cert=certificate();
        const auto bytes=rootCertificate(cert);
        if (bytes.isEmpty()) return emit toast("请选取一张公开根证书");
        const auto id=QString::fromLatin1(digest(bytes));
        if (!QDir().mkpath(root+"/trust") || !writeFile(root+"/trust/"+id+".pem",bytes))
            return emit toast("证书未保存");
        settings.setValue("certificate",id);
        settings.setValue("host",parts.value("host"));
        settings.setValue("port",number);
    }
    settings.setValue("mode",type);
    settings.sync();
    if (settings.status()!=QSettings::NoError) return emit toast("连接设置未保存");
    emit reload();
}

void Phone::network(bool available) {
    if (panel) panel->network(available);
}

void Phone::login(QString user,QString password,QString name,int action,QString code) {
    if (!panel || guard.locked() || busy()) return;
    if (host().isEmpty() || certificate().isEmpty() || !QFile::exists(certificate())) return emit toast("请先在连接设置中选择服务器和证书");
    if (needsLocal()) return allowLocal();
    if (action==2) panel->recoverAccount(host(),port(),certificate(),user,password,code);
    else panel->loginAccount(host(),port(),certificate(),name,user,password,action==1);
}
void Phone::probe() {
    if (guard.locked() || busy()) return;
    const auto roots=QSslCertificate::fromData(rootCertificate(certificate()));
    if (roots.isEmpty() || host().isEmpty()) return emit toast("请先设置公开根证书");
    if (needsLocal()) return allowLocal();
    auto *socket=new QSslSocket(this);
    auto config=QSslConfiguration::defaultConfiguration();
    config.setCaCertificates(roots);
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    config.setProtocol(QSsl::TlsV1_3);
    socket->setSslConfiguration(config);
    task="probe";
    emit changed();
    auto done=[this,socket](bool success) {
        if (task!="probe") return;
        const auto issue=socket->property("issue").toString();
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        reset();
        emit tested(success,issue);
    };
    connect(socket,&QSslSocket::sslErrors,this,[socket](const QList<QSslError> &errors) {
        QString issue="服务器证书未通过验证";
        for (const auto &error:errors) {
            if (error.error()==QSslError::HostNameMismatch) issue="证书与服务器地址不匹配";
            else if (error.error()==QSslError::CertificateExpired) issue="服务器证书已过期";
        }
        socket->setProperty("issue",issue);
    });
    connect(socket,&QSslSocket::encrypted,this,[done,socket]{
        done(socket->sessionProtocol()==QSsl::TlsV1_3 && !socket->peerCertificate().isNull());
    });
    connect(socket,&QSslSocket::errorOccurred,this,[socket,done](QAbstractSocket::SocketError error) {
        if (socket->property("issue").isNull()) {
            QString issue="未能连接，请检查网络和服务器地址";
            if (error==QAbstractSocket::RemoteHostClosedError) issue="对端在身份验证前断开了连接";
            if (error==QAbstractSocket::SslHandshakeFailedError) issue="未能完成安全连接，请检查网络和证书";
            socket->setProperty("issue",issue);
        }
        done(false);
    });
    QTimer::singleShot(5000,socket,[socket,done]{
        socket->setProperty("issue",QStringLiteral("连接超时，请检查网络或服务器状态"));
        done(false);
    });
    socket->connectToHostEncrypted(host(),quint16(port()));
}

int Phone::level() const { return qBound(0,settings.value("level",2).toInt(),3); }
void Phone::level(int value) {
    if (value<0 || value>3 || guard.locked() || !panel) return;
    settings.setValue("level",value);
    panel->setProperty("notification",value);
    dismiss();
    emit changed();
}

void Phone::cancelSelection() {
    // 会话结束后，系统晚到的文件或核验图片不能在新会话继续处理。
    if (task=="certificate" || task=="qr" || task=="portrait" || task=="image" ||
        task=="file" || task=="export" || pending()) reset();
}

void Phone::reset() {
    ++revision;
    task.clear(); waiting.clear(); digits.clear(); key.clear(); destination.clear(); path.clear(); message.clear();
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
    closePicker();
    files.clear(); picked.clear(); supply.reset();
#endif
    folder.reset();
    emit changed();
}
void Phone::choose(QString kind,QString id) {
    if (!panel || guard.locked() || busy()) return;
    const bool file=kind=="image" || kind=="file";
    if (!file && kind!="certificate" && kind!="portrait" && kind!="qr") return;
    destination=panel->destination();
    if (file && destination.isEmpty()) return emit toast("发文件前请先核验对方身份或检查群权限");
    key=file ? panel->property("peer").toString() : id;
    digits=panel->property("number").toString();
    task=kind;
    picker(kind=="file" || kind=="certificate" ? "*/*" : "image/*");
}
void Phone::imported(bool ok,bool save) {
    const auto token=revision;
    if (!ok || guard.locked()) {
        reset();
        return emit toast("文件未处理，请检查权限、大小和存储空间");
    }
    const auto url=QUrl::fromLocalFile(path);
    if (save) emit toast("已保存到所选位置");
    else if (task=="certificate") {
        if (trust(path)) emit toast("已读取证书，请核对指纹后保存");
        else emit toast("无法保存证书，请选择单张 PEM 格式的公开根证书");
    } else if (task=="portrait") {
        auto issue=panel->artwork()->replace(key,url);
        emit toast(issue.isEmpty() ? QStringLiteral("已更新本机头像") : issue);
    } else if (task=="qr") {
        connect(panel,&Panel::compared,this,[this,token]{
            if (revision==token) reset();
        },Qt::SingleShotConnection);
        panel->compare(key,digits,url,true);
        return;
    } else {
        task="pending";
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
        if (!panel || key!=panel->property("peer").toString() || destination!=panel->destination() ||
            !panel->checkFiles(files).isEmpty() || destination.isEmpty()) {
            reset();
            return emit toast("收件人或文件已变化，请重新选择");
        }
        for (const auto &file:std::as_const(files)) {
            const QFileInfo info(file.toLocalFile());
            picked.append(QVariantMap{{"name",info.fileName()},{"bytes",info.size()}});
        }
        emit changed();
#else
        resume(false);
#endif
        return;
    }
    reset();
}

void Phone::resume(bool cancel) {
    if (!pending()) return;
    if (cancel || !panel || guard.locked() || key!=panel->property("peer").toString()) return reset();
    if (panel->property("state")=="connecting") {
        emit changed();
        return;
    }
    // 重试时同时核对私聊安全号码或群成员版本。
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
    const auto urls=files;
#else
    const QList<QUrl> urls{QUrl::fromLocalFile(path)};
#endif
    const auto issue=panel->checkFiles(urls);
    if (issue.isEmpty() && destination==panel->destination() && !destination.isEmpty() &&
        !panel->property("fileBusy").toBool() && !panel->property("fileRetry").toBool()) {
        task="upload";
        emit changed();
        panel->submitFiles(urls,destination);
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
        if (!panel->property("fileBusy").toBool()) reset();
#endif
        return;
    }
    reset();
    emit toast(issue.isEmpty() ? QStringLiteral("收件人或连接已变化，请重新选择") : issue);
}

void Phone::receive(QString id,QString name,bool preview) {
    if (!panel || guard.locked() || busy() || panel->property("fileBusy").toBool() ||
        panel->property("fileRetry").toBool() || !panel->property("attachments").toBool() ||
        panel->suggestion(name).isEmpty() || name.contains('/') || name.contains('\\')) return;
    folder=std::make_shared<QTemporaryDir>(root+"/scratch/job-XXXXXX");
    if (!folder->isValid()) { reset(); return emit toast("没有足够的临时空间"); }
#ifdef Q_OS_IOS
    if (!Apple::protect(folder->path())) { reset(); return emit toast("无法保护临时文件"); }
#endif
    task=preview ? "preview" : "download";
    message=id;
    path=folder->filePath(name);
    key=panel->property("peer").toString();
    emit changed();
    panel->saveFile(id,QUrl::fromLocalFile(path));
}
void Phone::finish(bool ok) {
    if (task=="upload") {
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
        // 本次信号早于下一项启动，等队列推进后再释放整批临时文件。
        QTimer::singleShot(0,this,[this,token=revision] {
            if (token==revision && task=="upload" && panel &&
                !panel->property("fileBusy").toBool() && !panel->property("fileRetry").toBool()) reset();
        });
        return;
#else
        return reset();
#endif
    }
    if (task!="download" && task!="preview") return;
    if (!ok || guard.locked() || key!=panel->property("peer").toString()) return reset();
    if (task=="preview") {
        const auto media=QMimeDatabase().mimeTypeForFile(path,QMimeDatabase::MatchExtension).name();
        if (Privacy::preview(path,media,QFileInfo(path).fileName()).isEmpty()) {
            reset();
            return emit toast("无法预览这张图片，可选择保存文件");
        }
        emit display(QUrl::fromLocalFile(path),QFileInfo(path).fileName(),
                     !adjacent(-1).isEmpty(),!adjacent(1).isEmpty());
    } else savePreview();
}
QVariantMap Phone::adjacent(int step) const {
    if ((step!=-1 && step!=1) || task!="preview" || guard.locked() ||
        key!=panel->property("peer").toString() || message.isEmpty()) return {};
    const auto rows=panel->messages();
    const auto row=[rows](int i) { return rows->data(rows->index(i),Qt::UserRole).toMap(); };
    int cursor=0;
    while (cursor<rows->rowCount() && row(cursor).value("id").toString()!=message) ++cursor;
    if (cursor==rows->rowCount()) return {};
    for (int i=cursor+step;i>=0 && i<rows->rowCount();i+=step) {
        const auto item=row(i);
        const auto type=item.value("media").toString();
        if (item.value("file").toBool() && (type=="image/png" || type=="image/jpeg") &&
            !item.value("id").toString().isEmpty()) return item;
    }
    return {};
}
void Phone::release(int step) {
    if (task!="preview") return;
    const auto item=adjacent(step);
    reset();
    if (!item.isEmpty()) receive(item.value("id").toString(),item.value("body").toString(),true);
}
void Phone::savePreview() {
    if ((task!="preview" && task!="download") || guard.locked() || !QFileInfo::exists(path)) return;
    task="export";
    picker(QMimeDatabase().mimeTypeForFile(path,QMimeDatabase::MatchExtension).name(),QFileInfo(path).fileName());
}
