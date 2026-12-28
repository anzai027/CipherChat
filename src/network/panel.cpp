#include "panel.h"
#include "notice.h"
#include "privacy.h"
#include "attachment.h"
#include <QHostAddress>
#ifndef CIPHERCHAT_NATIVE
#include <QQmlContext>
#include <QQmlEngine>
#endif
#include <QSet>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QRegularExpression>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <utility>

// 只拆开管理员提供的地址和端口，不推断协议或证书。
QVariantMap Panel::address(QString text) const {
    text=text.trimmed();
    static const QRegularExpression unsafe(R"([\p{Z}\p{C}/\\@?#])");
    if (text.isEmpty() || text.size()>261 || text.contains(unsafe)) return {};
    static const QRegularExpression pair(R"(\A(?:\[([^\[\]]+)\]|([^:\[\]]+))(?::([0-9]{1,5}))?\z)");
    const auto parts=pair.match(text);
    const int port=parts.captured(3).toInt();
    if (!parts.captured(3).isEmpty() && (port<1 || port>65535)) return {};
    auto host=parts.captured(2);
    if (host.isEmpty()) {
        host=parts.hasMatch() ? parts.captured(1) : text;
        QHostAddress ip;
        if (!ip.setAddress(host) || ip.protocol()!=QAbstractSocket::IPv6Protocol) return {};
    } else {
        static const QRegularExpression valid(R"(\A[\p{L}\p{M}\p{N}._-]+\z)");
        if (!valid.match(host).hasMatch()) return {};
    }
    if (host.size()>253) return {};
    return {{"host",host},{"port",port}};
}

QVariantMap Panel::suggestion(const QString &name) const {
    Attachment::Description file{QUuid::createUuid(),QUuid::createUuid(),0,name,"application/octet-stream"};
    if (!file.valid()) return {};
    auto suffix=QFileInfo(name).suffix();
    static const QRegularExpression simple("^[A-Za-z0-9]{1,16}$");
    if (!simple.match(suffix).hasMatch()) suffix.clear();
    QStringList filters{"所有文件 (*)"};
    if (!suffix.isEmpty()) filters.prepend(suffix.toUpper()+" 文件 (*."+suffix+")");
    return {{"url",QUrl::fromLocalFile(QDir(downloads).filePath(name))},{"suffix",suffix},{"filters",filters}};
}


namespace {
QString identity(const QVariantMap &row) {
    return row.value("id").toString()+(row.value("mine").toBool() ? "/1/" : "/0/")+row.value("author").toString();
}

void fileRow(QVariantMap &row) {
    const auto body=row.value("body").toString();
    if (!Attachment::encoded(body)) return;
    Attachment::Description file;
    const auto valid=Attachment::inspect(body,file);
    row["body"]=valid ? file.name : QStringLiteral("无法识别此文件");
    row["file"]=valid;
    row["bytes"]=file.size;
    row["media"]=file.media;
    row["fileEnvelope"]=true;
    row["resend"]=false;
}
}

bool Panel::bundled() const {
    return !QCoreApplication::arguments().contains("--local") && QFile::exists(":/trust/ca.pem");
}

QString Panel::azure() {
    QFile preset(":/trust/azure.txt");
    if (!preset.open(QIODevice::ReadOnly) || QCoreApplication::arguments().contains("--local")) return {};
    const auto ip=QString::fromLatin1(preset.read(16));
    const QHostAddress address(ip);
    return address.protocol()==QAbstractSocket::IPv4Protocol && address.toString()==ip &&
           address!=QHostAddress::AnyIPv4 && !address.isLoopback() && !address.isMulticast() &&
           address!=QHostAddress::Broadcast ? ip : QString{};
}

#ifndef CIPHERCHAT_NATIVE
void Panel::bind(QQmlEngine &engine) {
    Art::mount(engine);
    filePreviews.mount(engine);
    engine.rootContext()->setContextProperty("chat",this);
}
#endif

Panel::Panel(const QString &path, bool accounts, const QString &folder)
    : downloads(folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : folder),
      images(path), worker(new QObject), accountMode(accounts) {
    preferences=QUrl::fromLocalFile(QFileInfo(path+".connection.ini").absoluteFilePath());
    worker->moveToThread(&thread);
    connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
    thread.start();
    QMetaObject::invokeMethod(worker,[this,path]{
        wire = new Messenger(path,accountMode);
        wire->setParent(worker);
        connect(wire,&Messenger::online,worker,[this]{
            const auto ready=wire->groupsReady();
            const auto files=wire->attachmentsReady();
            QMetaObject::invokeMethod(this,[this,ready,files]{
                notice.clear(); state="online"; roomsAvailable=ready; filesAvailable=files; emit changed();
            });
        });
        connect(wire,&Messenger::groupSaved,this,[this](const QString &id){ pendingRoom=id; });
        connect(wire,&Messenger::groupsChanged,this,[this](const QJsonArray &rows){
            rooms.clear();
            for (const auto &value : rows) {
                auto row=value.toObject().toVariantMap();
                decorate(row);
                rooms.insert(row.value("room").toString(),row);
            }
            refresh();
            if (!pendingRoom.isEmpty() && rooms.contains(pendingRoom)) {
                const auto id=std::exchange(pendingRoom,{});
                const auto row=rooms.value(id);
                if (!suspended && state=="online" && row.value("joined").toBool() &&
                    !row.value("blocked").toBool() && row.value("role")=="owner") emit roomCreated(id);
            }
        });
        connect(wire,&Messenger::groupSummaryChanged,this,[this](const QVariantMap &value){
            groupStats=value;
            refresh();
        });
        connect(wire,&Messenger::groupHistoryChanged,this,[this](const QString &room,const QString &sent){
            if (roomSelected && peer==room && pages.open && !sent.isEmpty()) {
                auto matches=[&](const auto &row){return row.value("mine").toBool() && row.value("id")==sent;};
                if (std::none_of(groupRows.cbegin(),groupRows.cend(),matches) &&
                    std::any_of(pages.rows.cbegin(),pages.rows.cend(),matches)) return loadGroup(0,false,sent);
            }
            if (cachedRoom==room) cachedRoom.clear();
            if (roomSelected && peer==room) loadGroup(0,true);
        });
        connect(wire,&Messenger::signedIn,this,[this](const QJsonObject &profile){
            this->profile=profile.toVariantMap(); nick=profile.value("name").toString();
            for (auto &room:rooms) decorate(room);
            refresh();
        });
        connect(wire,&Messenger::accountEvent,this,[this](const QString &type,const QJsonObject &fields){
            if (type=="search_result") { match=fields.value("match").toObject().toVariantMap(); searched=true; }
            else { requests=fields.value("requests").toArray().toVariantList(); blocks=fields.value("blocks").toArray().toVariantList(); }
            emit changed();
        });
        connect(wire,&Messenger::stopped,this,[this](QString why){
            security.clear();
            detailId.clear(); messageInfo.clear(); targets.clear();
            state=why=="reconnecting" ? "connecting" : "offline";
            notice=why=="closed" ? QString{} : why;
            if (why=="closed") warnings.clear();
            online.clear(); details.clear(); listed=false;
            pendingRoom.clear(); cachedRoom.clear(); pages={};
            resetMatches();
            if (accountMode && state=="offline") {
                // 重新登录后由用户选择会话，自动重连保留原位置。
                peer.clear(); number.clear(); trust.clear(); nick.clear();
                roomSelected=false; incoming=0; cursor=0;
                boundary.clear(); quoted.clear(); quote.clear(); needle.clear(); section.clear();
                groupRows.clear(); rooms.clear(); groupStats.clear();
                statistics.clear(); unread.clear();
                origin.clear(); authenticatedFiles.clear(); filePreviews.clear();
                // 保留此资料内仍需确认或重试的发送，其余记录从加密历史取回。
                history.removeIf([](const auto &row){ return !row.value("pending").toBool(); });
            }
            ++revision;
            roomsAvailable=false;
            filesAvailable=false;
            searched=false; match.clear(); requests.clear(); blocks.clear(); profile.clear(); used.clear(); encrypted=false; refresh();
        });
        connect(wire,&Messenger::notice,this,&Panel::report);
        connect(wire,&Messenger::outgoingImage,this,[this](QString peer,QString id,const QByteArray &image){
            if (suspended || state!="online" || peer.isEmpty() || id.isEmpty()) return;
            // 本机选的图片和已下载的文件分开记录。
            filePreviews.insert(peer+"/sent/"+id,image);
        });
        connect(wire,&Messenger::fileQueued,this,[this](QString peer,QString id,QString name,QString media,qint64 bytes){
            append(peer,{{"mine",true},{"sender",nick},{"body",name},{"file",true},{"media",media},
                         {"bytes",bytes},{"fileEnvelope",true},{"id",id},{"pending",true},{"mark","sending"},{"status","等待确认"}});
        });
        connect(wire,&Messenger::fileProgress,this,[this](const QString &stage,qint64 bytes,qint64 total){
            fileBusy=true;
            fileRetry=false;
            fraction=total>0 && (stage=="upload" || stage=="download") ? double(bytes)/total : -1;
            if (stage=="encrypt") fileStatus="正在准备文件…";
            else if (stage=="authenticate") fileStatus="正在检查文件…";
            else fileStatus=QStringLiteral("%1 %2%").arg(stage=="upload" ? QStringLiteral("上传") : QStringLiteral("下载"))
                .arg(total>0 ? bytes*100/total : 0);
            emit changed();
        });
        connect(wire,&Messenger::fileComplete,this,[this](const QString &stage,const QString &error){
            fileBusy=false;
            fileRetry=stage=="retry";
            if (fileRetry) {
                fileStatus="传输中断，恢复连接后可以重试。";
                emit changed();
                return;
            }
            if (stage=="authenticated" && fileMessage.isEmpty()) {
                fileStatus.clear();
            } else if (stage=="authenticated") {
                const bool again=authenticatedFiles.contains(fileMessage);
                if (!again && authenticatedFiles.size()>=256) authenticatedFiles.erase(authenticatedFiles.begin());
                authenticatedFiles.insert(fileMessage);
                fileStatus.clear();
                if (!suspended) {
                    if (again) emit feedback("已另存一份");
                    else emit feedback("已保存到本机",fileMessage);
                }
            } else if (stage=="envelope_attempted") {
                fileStatus.clear();
            } else if (error=="blob_cancelled") {
                fileStatus.clear();
                if (!suspended) emit feedback("已取消传输");
            } else if (Notice::urgent(error)) {
                fileStatus.clear();
                report(error);
            } else {
                fileStatus=Notice::text(error);
                if (fileStatus.isEmpty()) fileStatus="文件传输失败，请稍后重试。";
            }
            if (stage!="envelope_attempted" && !queue.isEmpty()) {
                queue.clear();
                fileStatus+="其余文件已停止发送。";
            }
            fileMessage.clear();
            if (fileStatus.isEmpty()) origin.clear();
            emit transferFinished(stage=="authenticated");
            advance();
            refresh();
        });
        connect(wire,&Messenger::filePreview,this,[this](const QByteArray &image){
            if (fileMessage.isEmpty()) return;
            filePreviews.insert(fileMessage,image);
        });
        connect(wire,&Messenger::roster,this,[this](QJsonArray list){
            online.clear(); details.clear(); listed=true;
            for (const auto &v : list) {
                auto f=v.toObject(); auto id=f.value("account").toString();
                names.insert(id,f.value("name").toString());
                details.insert(id,f.toVariantMap());
                if (f.value("online").toBool(true)) online.insert(id);
            }
            refresh(); inspect();
            emit identitiesChanged();
        });
        connect(wire,&Messenger::updated,this,&Panel::inspect);
        connect(wire,&Messenger::historyChanged,this,[this](const QVariantMap &summary){statistics=summary; refresh();});
        connect(wire,&Messenger::incoming,this,&Panel::notify);
        connect(wire,&Messenger::receivedMessage,this,[this](QString from,QString id,QString body,QString reply){
            notify({},from,body);
            used.insert(from);
            if (reading && peer==from) seen();
            else if (!accountMode) ++unread[from];
            append(from,{{"mine",false},{"sender",names.value(from,from)},{"body",body},{"id",id},{"reply",reply}});
        });
        connect(wire,&Messenger::delivered,this,[this](QString id){
            for (auto &row : records(id)) if (row.value("mine").toBool() && row.value("id")==id) {
                used.insert(row.value("account").toString());
                if (!row.value("read").toBool()) { row["status"]="对方设备已解密"; row["mark"]="double"; }
                row["pending"]=false; row["retry"]=false; row["resend"]=false; row["delivered"]=true;
                break;
            }
            refresh(); inspect();
        });
        connect(wire,&Messenger::read,this,[this](QString id){
            for (auto &row : records(id)) if (row.value("mine").toBool() && row.value("id")==id) {
                row["mark"]="read"; row["status"]="对方已读"; row["read"]=true; row["delivered"]=true;
                row["pending"]=false; row["retry"]=false; row["resend"]=false;
                break;
            }
            refresh();
        });
        connect(wire,&Messenger::result,this,[this](QString id,bool ok,QString why){
            for (auto &row : records(id)) if (row.value("mine").toBool() && row.value("id")==id) {
                if (ok) used.insert(row.value("account").toString());
                else if (Notice::urgent(why)) report(why);
                if (row.value("delivered").toBool()) break;
                row["mark"]=ok ? "saved" : why=="delivery_unknown" ? "unknown" :
                    why=="message_expired" ? "expired" : why=="device_replaced" ? "invalid" : "failed";
                if (ok) row["status"]=why=="queued" ? QStringLiteral("服务器已保存 · 待送达") :
                    why=="stored" ? QStringLiteral("服务器已保存 · 等待对方解密") : QStringLiteral("服务器已确认转发 · 等待对方解密");
                else if (why=="message_expired" || why=="device_replaced") {
                    row["status"]=why=="message_expired" ? QStringLiteral("服务器密文已过期") : QStringLiteral("对方设备已更换 · 旧密文失效");
                    row["pending"]=false; row["retry"]=false; row["resend"]=!row.value("fileEnvelope").toBool();
                    break;
                } else row["status"]=why=="delivery_unknown" ? QStringLiteral("送达结果未知 · 可重试") : QStringLiteral("发送失败 · ")+why;
                row["pending"]=true; row["retry"]=!ok;
                row["draft"]=!ok && (why=="claim_failed" || why=="session_failed" || why=="no_prekey" ||
                                      why=="prekey_not_ready" || why=="prekey_busy" || why=="prekey_storage" ||
                                      why=="prekey_device_replaced" || why=="prekey_invalid_material" ||
                                      why=="identity_version_mismatch" ||
                                      why=="session_timeout" || why=="trust_or_connection_required" || why=="draft_not_sent");
                if (row.value("fileEnvelope").toBool() && row.value("draft").toBool()) {
                    row["pending"]=false; row["retry"]=false; row["draft"]=false;
                    row["status"]="描述未能加密发送，请检查身份后重新选取文件";
                }
                break;
            }
            refresh(); inspect();
        });
        const auto queue = wire->pendingMessages();
        const auto cached=wire->cachedContacts();
        QMetaObject::invokeMethod(this,[this,queue,cached]{
            for (const auto &item : cached) {
                const auto row=item.toObject();
                names.insert(row.value("account").toString(),row.value("name").toString());
            }
            for (auto it=queue.begin(); it!=queue.end(); ++it) {
                const auto account=it.value().toObject().value("to").toString().section('/',0,0);
                append(account,{{"mine",true},{"sender","本机"},{"id",it.key()},{"body","待发送消息"},{"restored",true},
                                {"status","等待重试"},{"mark","unknown"},{"pending",true},{"retry",true}});
            }
        });
    });
}
QString Panel::problem() const {
    if (notice.isEmpty() || state!="offline") return {};
    // 登录时旧连接未释放也会触发冲突。
    if (notice=="identity_conflict")
        return QStringLiteral("设备身份冲突。先确认原连接已断开，再用原设备登录。若仍有冲突，请停止发送并核对设备，切勿卸载。");
    const auto text=Notice::text(notice);
    return text.isEmpty() ? QStringLiteral("登录未完成，请检查网络和账号设置。") : text;
}

void Panel::report(const QString &code) {
    notice=code;
    const auto text=Notice::text(code);
    if (Notice::urgent(code)) {
        if (!warnings.contains(text)) warnings.append(text);
    } else if (!text.isEmpty() && !suspended) {
        emit feedback(code=="invalid_credentials" ? QStringLiteral("当前密码不正确。") : text);
    }
    emit changed();
}

void Panel::acknowledge() {
    if (warnings.isEmpty()) return;
    warnings.removeFirst();
    emit changed();
}

Panel::~Panel() { thread.quit(); thread.wait(); }

void Panel::resetForm() {
    // 换表单只清理上次输入错误。
    static const QSet<QString> fields{
        "invalid_credentials","invalid_registration","invalid_login","empty_name","invalid_nickname",
        "invalid_username","invalid_password","short_password","long_password",
        "missing_recovery","invalid_recovery","registration_unavailable"
    };
    if (state!="offline" || Notice::urgent(notice) || !fields.contains(notice)) return;
    notice.clear();
    emit changed();
}

void Panel::login(QString host,int port,QString ca,QString name) {
    if (accountMode) { emit endpoint(host,port,ca,name); return; }
    if (state!="offline") return;
    if (host.isEmpty() || port<1 || port>65535 || ca.isEmpty() || name.trimmed().isEmpty()) {
        notice="missing_login"; emit changed(); return;
    }
    nick=name.trimmed(); notice.clear(); state="connecting";
    emit endpoint(host,port,ca,nick); emit changed();
    QMetaObject::invokeMethod(worker,[this,host,port,ca,name=nick]{wire->login(host,quint16(port),ca,name);});
}
bool Panel::validUsername(const QString &name) const {
    static const QRegularExpression username("^[A-Za-z0-9_]{3,24}\\z");
    return username.match(name.trimmed()).hasMatch();
}

QString Panel::passwordIssue(const QString &password) const {
    const auto length=password.toUtf8().size();
    if (length<12) return QStringLiteral("short_password");
    if (length>256) return QStringLiteral("long_password");
    return {};
}

void Panel::loginAccount(QString host,int port,QString ca,QString name,QString user,QString password,bool create) {
    if (!accountMode || state!="offline") return;
    if (host.isEmpty() || port<1 || port>65535 || ca.isEmpty()) notice="missing_connection";
    else if (create && name.trimmed().isEmpty()) notice="empty_name";
    else if (user.trimmed().isEmpty() || password.isEmpty()) notice="invalid_login";
    else if (create && !validUsername(user)) notice="invalid_username";
    else if (create && !profileIssue(name,{},{}).isEmpty()) notice="invalid_nickname";
    else notice=passwordIssue(password);
    if (!notice.isEmpty()) { emit changed(); return; }
    state="connecting"; emit changed();
    QMetaObject::invokeMethod(worker,[this,host,port,ca,name,user,password,create]{
        wire->loginAccount(host,quint16(port),ca,create ? name.trimmed() : QString{},user.trimmed(),password,create);
    });
}
void Panel::changePassword(QString previous,QString password) {
    if (accountMode && state=="online")
        QMetaObject::invokeMethod(worker,[this,previous,password]{wire->changePassword(previous,password);});
}
void Panel::recoverAccount(QString host,int port,QString ca,QString user,QString password,QString code) {
    if (!accountMode || state!="offline") return;
    if (host.isEmpty() || port<1 || port>65535 || ca.isEmpty() || user.trimmed().isEmpty() || code.trimmed().size()!=32) {
        notice="missing_recovery"; emit changed(); return;
    }
    notice.clear(); state="connecting"; emit changed();
    QMetaObject::invokeMethod(worker,[this,host,port,ca,user,password,code]{
        wire->recoverAccount(host,quint16(port),ca,user.trimmed(),password,code.trimmed());
    });
}
void Panel::replaceContact(QString account) {
    if (!accountMode || state!="online" || account!=peer || trust!="changed") return;
    QMetaObject::invokeMethod(worker,[this,account]{
        const bool ok=wire->replace(account);
        QMetaObject::invokeMethod(this,[this,account,ok]{
            if (ok) {
                used.remove(account);
                for (auto &row : history) if (row.value("account")==account && row.value("pending").toBool()) {
                    row["pending"]=false; row["retry"]=false; row["mark"]="invalid"; row["status"]="身份已更换 · 旧密文已取消";
                }
                emit feedback("已更换设备，请再次核对安全号码");
                emit identitiesChanged();
            } else emit feedback("无法确认这台新设备，请重新核验。");
            refresh(); inspect();
        });
    });
}
void Panel::accountAction(QString type,QJsonObject fields) {
    if (accountMode && state=="online")
        QMetaObject::invokeMethod(worker,[this,type,fields]{wire->accountAction(type,fields);});
}
void Panel::search(QString user) {
    searched=false; match.clear(); emit changed();
    accountAction("search",{{"username",user.trimmed()}});
}
void Panel::relate(QString account,QString action) { accountAction("contact",{{"to",account},{"action",action}}); }
QString Panel::profileIssue(QString name,QString avatar,QString bio) const {
    static const QRegularExpression nick(QStringLiteral("^[\\p{L}\\p{N}_-]{1,24}\\z"));
    static const QRegularExpression control(QStringLiteral("[\\p{Cc}]"));
    if (!nick.match(name.trimmed()).hasMatch()) return Notice::text("invalid_nickname");
    if (avatar.toUtf8().size()>12 || avatar.contains(control)) return QStringLiteral("头像符号太长或含特殊字符，请换一个。");
    if (bio.toUtf8().size()>192 || bio.contains(control)) return QStringLiteral("简介太长或含特殊字符，请精简后保存。");
    return {};
}
void Panel::edit(QString name,QString avatar,QString bio) { accountAction("profile",{{"name",name.trimmed()},{"avatar",avatar},{"bio",bio}}); }
QVariantMap Panel::contact() const {
    if (roomSelected) return {};
    auto row=details.value(peer);
    row["online"]=online.contains(peer);
    const auto status=statistics.value(peer).toMap();
    row.insert("pinned",status.value("pinned",false));
    row.insert("muted",status.value("muted",false));
    return row;
}
namespace {
// 排序前只读一次各行的置顶、时间和同时间排序字段。
void arrange(QList<QVariantMap> &rows,const QString &field) {
    using namespace Qt::Literals::StringLiterals;
    if (rows.size()<2) return;
    struct Rank {
        bool pinned;
        qint64 stamp;
        QString key;
        QVariantMap row;
    };
    QList<Rank> ranks;
    ranks.reserve(rows.size());
    for (auto &row:rows)
        ranks.append({row.value(u"pinned"_s).toBool(),row.value(u"last"_s).toLongLong(),
                      row.value(field).toString(),std::move(row)});
    std::sort(ranks.begin(),ranks.end(),[](const auto &a,const auto &b) {
        if (a.pinned!=b.pinned) return a.pinned;
        if (a.stamp!=b.stamp) return a.stamp>b.stamp;
        return a.key<b.key;
    });
    for (qsizetype i=0;i<ranks.size();++i) rows[i]=std::move(ranks[i].row);
}

QVariantList faces(const QVariantMap &room) {
    auto members=room.value("members").toList();
    std::sort(members.begin(),members.end(),[](const QVariant &a,const QVariant &b){
        return a.toMap().value("account").toString()<b.toMap().value("account").toString();
    });
    return members.mid(0,9);
}
}

void Panel::decorate(QVariantMap &row) const {
    auto members=row.value("members").toList();
    row["role"]="member";
    for (auto &value:members) {
        auto person=value.toMap();
        if (person.value("account")==profile.value("account")) {
            row["role"]=person.value("role");
            person["name"]=profile.value("name");
            person["avatar"]=profile.value("avatar");
        }
        const auto account=person.value("account").toString();
        const bool self=account==profile.value("account").toString();
        const auto contact=details.value(account);
        person["contact"]=!contact.isEmpty();
        person["username"]=(self ? profile : contact).value("username").toString();
        person["online"]=!self && !contact.isEmpty() && online.contains(account);
        if (person.value("name").toString().isEmpty()) person["name"]="群成员";
        value=person;
    }
    row["members"]=members;
    row["faces"]=faces(row);
}

QVariantMap Panel::group() const {
    if (!roomSelected) return {};
    auto row=rooms.value(peer);
    const auto status=groupStats.value(peer).toMap();
    row["pinned"]=status.value("pinned",false);
    row["muted"]=status.value("muted",false);
    if (!row.contains("faces")) decorate(row);
    if (row.value("role")=="owner" || row.value("role")=="admin") {
        QVariantList pending;
        for (const auto &id:row.value("offers").toList()) {
            auto friendRow=details.value(id.toString());
            friendRow["account"]=id;
            friendRow["invited"]=true;
            if (friendRow.value("name").toString().isEmpty()) friendRow["name"]="受邀好友";
            pending.append(friendRow);
        }
        row["pending"]=pending;
    }
    return row;
}
QVariantList Panel::groups() const {
    QList<QVariantMap> result;
    for (auto it=rooms.cbegin(); it!=rooms.cend(); ++it) {
        auto row=it.value();
        const auto status=groupStats.value(it.key()).toMap();
        for (const auto &key : {"pinned","muted","last","unread"}) row.insert(key,status.value(key));
        result.append(row);
    }
    std::sort(result.begin(),result.end(),[](const auto &a,const auto &b){
        if (a.value("pinned")!=b.value("pinned")) return a.value("pinned").toBool();
        if (a.value("last")!=b.value("last")) return a.value("last").toLongLong()>b.value("last").toLongLong();
        return a.value("name").toString()<b.value("name").toString();
    });
    QVariantList rows;
    for (const auto &row : result) rows.append(row);
    return rows;
}
QVariantList Panel::groupFriends() const {
    QVariantList rows;
    for (const auto &row : details) rows.append(row);
    std::sort(rows.begin(),rows.end(),[](const auto &a,const auto &b){
        const auto x=a.toMap(),y=b.toMap();
        const auto order=QString::localeAwareCompare(x.value("name").toString(),y.value("name").toString());
        return order ? order<0 : x.value("account").toString()<y.value("account").toString();
    });
    return rows;
}
QVariantMap Panel::conversation(const QString &key) const {
    if (!accountMode || suspended || state!="online") return {};
    for (int i=0;i<inbox.rowCount();++i) {
        const auto item=inbox.data(inbox.index(i),Qt::UserRole).toMap();
        if (item.value("key")!=key) continue;
        const bool group=item.value("group").toBool();
        if (group && !item.value("joined").toBool()) return {};
        if (item.value(group ? "room" : "account").toString().isEmpty()) return {};
        return item;
    }
    return {};
}
void Panel::configure(QString key,bool pinned,bool muted) {
    const auto item=conversation(key);
    if (item.isEmpty()) return;
    const bool group=item.value("group").toBool();
    const auto id=item.value(group ? "room" : "account").toString();
    QMetaObject::invokeMethod(worker,[this,id,pinned,muted,group]{
        if (suspended.load()) return;
        if (group) wire->groupSettings(id,pinned,muted);
        else wire->historySettings(id,pinned,muted);
    });
}
void Panel::markRead(QString key) {
    const auto item=conversation(key);
    if (item.value("unread").toInt()<=0) return;
    const bool group=item.value("group").toBool();
    const auto id=item.value(group ? "room" : "account").toString();
    QMetaObject::invokeMethod(worker,[this,id,group]{
        if (suspended.load()) return;
        if (group) wire->groupSeen(id);
        else wire->historySeen(id);
    });
}
void Panel::clearConversation(QString key) {
    const auto item=conversation(key);
    if (item.isEmpty()) return;
    const bool group=item.value("group").toBool();
    clear(item.value(group ? "room" : "account").toString(),group);
}
void Panel::settings(bool pinned,bool muted) {
    if (accountMode && !peer.isEmpty()) QMetaObject::invokeMethod(worker,[this,id=peer,pinned,muted,group=roomSelected]{
        if (group) wire->groupSettings(id,pinned,muted);
        else wire->historySettings(id,pinned,muted);
    });
}
void Panel::seen() {
    if (accountMode && !peer.isEmpty()) QMetaObject::invokeMethod(worker,[this,id=peer,group=roomSelected]{
        if (suspended.load()) return;
        if (group) wire->groupSeen(id);
        else wire->historySeen(id);
    });
}
void Panel::notify(const QString &room,const QString &from,const QString &text) {
    const auto target=room.isEmpty() ? from : room;
    if (suspended || notification<0 || notification>=3 || (reading && peer==target) ||
        (room.isEmpty() ? statistics : groupStats).value(target).toMap().value("muted").toBool()) return;
    QString message=QStringLiteral("收到新消息");
    if (notification<2) message=names.value(from,QStringLiteral("联系人"));
    if (notification==0) message+=QStringLiteral(" · ")+(Attachment::encoded(text) ? QStringLiteral("[附件]") : text.left(180));
    emit banner(message);
}

void Panel::audit() {
    if (suspended) return;
    QMetaObject::invokeMethod(worker,[this]{
        auto snapshot=wire->security();
        QMetaObject::invokeMethod(this,[this,snapshot]{
            if (suspended || (snapshot.value("tls").toBool() && state!="online")) return;
            security=snapshot;
            int count=0;
            for (const auto &room:std::as_const(rooms))
                for (const auto &person:room.value("members").toList())
                    if (person.toMap().value("trust")=="changed") ++count;
            security["alerts"]=count;
            emit changed();
        });
    });
}

void Panel::suspend() {
    suspended=true;
    ++revision;
    cachedRoom.clear(); pages={};
    resetMatches();
    reading=false;
    cancelFile();
}

void Panel::network(bool available) {
    QMetaObject::invokeMethod(worker,[this,available]{wire->network(available);});
}
void Panel::setReading(bool value) {
    reading=value && !suspended;
    if (reading) seen();
}
void Panel::quoteMessage(QString id,QString text) {
    if (!accountMode) return;
    quoted=id; quote=text.left(70); emit changed();
}
QVariantMap Panel::original(const QString &id) const {
    if (id.isEmpty()) return {};
    QVariantMap found;
    for (const auto &row : displayed()) {
        if (row.value("account")!=peer || row.value("id")!=id) continue;
        // 多人同号时无法确认引用的发言人。
        if (!found.isEmpty()) return {};
        found=row;
    }
    return found;
}

QString Panel::senderName(const QVariantMap &message) const {
    if (message.isEmpty()) return {};
    if (message.value("mine").toBool()) return QStringLiteral("我");
    if (!roomSelected) return names.value(peer);
    return message.value("sender").toString();
}

QString Panel::reference(QString id,bool named) const {
    const auto row=original(id);
    if (row.isEmpty()) return QStringLiteral("较早的消息");
    const auto text=row.value("body").toString().left(70);
    const auto name=named ? senderName(row) : QString{};
    return name.isEmpty() ? text : name+QStringLiteral("：")+text;
}
QList<QVariantMap> &Panel::records(const QString &id) {
    if (!roomSelected && pages.open && std::none_of(history.cbegin(),history.cend(),[&](const auto &row){
        return row.value("mine").toBool() && row.value("id")==id;
    })) return pages.rows;
    return history;
}
const QList<QVariantMap> &Panel::displayed() const {
    if (pages.open) return pages.rows;
    return roomSelected ? groupRows : history;
}
void Panel::olderHistory() {
    if (!older() || pages.request || suspended) return;
    pages.request=pages.open ? pages.next : cursor;
    if (roomSelected) loadGroup(pages.request);
    else load(pages.request);
}
void Panel::latestHistory() {
    if (!pages.open && !pages.request) return;
    pages={};
    refresh();
}
void Panel::prepend(qint64 next,const QList<QVariantMap> &batch) {
    if (!pages.hit.isEmpty()) {
        const auto hit=pages.hit;
        pages.hit.clear();
        const auto index=position(batch,hit);
        if (index<0) {
            emit feedback("没有找到这条消息，请重新搜索");
            return;
        }
        // 只展示命中附近连续的一页，不能和未读到的后续记录拼接。
        pages.rows=batch;
        pages.next=next;
        pages.open=pages.gap=true;
        refresh();
        const auto word=hit.value("word").toString();
        emit located(index,hit.value("id").toString(),hit.value("author").toString(),
                     int(hit.value("body").toString().indexOf(word,0,Qt::CaseInsensitive)),int(word.size()));
        return;
    }
    // 翻页只扩展当前阅读区，不挤掉其他会话与最新消息。
    if (!pages.open) {
        for (const auto &row:displayed())
            if (row.value("account")==peer) pages.rows.append(row);
        pages.open=true;
    }
    pages.next=next;
    QSet<QString> known;
    for (const auto &row:std::as_const(pages.rows)) known.insert(identity(row));
    QList<QVariantMap> prefix;
    for (const auto &row:batch)
        if (!known.contains(identity(row))) prefix.append(row);
    pages.rows=prefix+pages.rows;
    const int limit=roomSelected ? 180 : 512;
    if (pages.rows.size()>limit) {
        pages.rows.resize(limit);
        pages.gap=true;
    }
    refresh();
}
void Panel::updatePages(const QList<QVariantMap> &current) {
    if (current.isEmpty()) return;
    QHash<QString,qsizetype> known;
    for (qsizetype i=0;i<pages.rows.size();++i) known.insert(identity(pages.rows.at(i)),i);
    qsizetype tail=-1;
    const auto last=pages.rows.size()-1;
    for (qsizetype i=0;i<current.size();++i) {
        const auto &row=current.at(i);
        const auto index=known.value(identity(row),-1);
        if (index<0) continue;
        pages.rows[index]=row;
        if (index==last) tail=i;
    }
    if (pages.gap) return;
    // 没有相接的记录时显示回到最新入口，避免把两段记录拼在一起。
    if (tail<0) { pages.gap=true; return; }
    const int limit=roomSelected ? 180 : 512;
    for (qsizetype i=tail+1;i<current.size();++i) {
        if (pages.rows.size()>=limit) { pages.gap=true; break; }
        pages.rows.append(current.at(i));
    }
}
void Panel::load(qint64 before) {
    if (!accountMode || peer.isEmpty()) return;
    QMetaObject::invokeMethod(worker,[this,id=peer,before,ticket=revision]{
        const auto page=wire->historyPage(id,before);
        QMetaObject::invokeMethod(this,[this,id,before,page,ticket]{
            if (id!=peer || roomSelected || ticket!=revision) return;
            if (before && pages.request!=before) return;
            if (before) pages.request=0;
            if (page.value("error").toBool()) {
                if (before) pages.hit.clear();
                report("history_storage_unavailable");
                return;
            }
            const auto next=page.value("next").toLongLong();
            QList<QVariantMap> older;
            for (const auto &value : page.value("rows").toList()) {
                auto row=value.toMap();
                fileRow(row);
                const auto mine=row.value("mine").toBool();
                const auto found=std::find_if(history.begin(),history.end(),[&](const auto &item) {
                    return item.value("account")==id && item.value("id")==row.value("id") && item.value("mine")==mine;
                });
                if (found!=history.end()) {
                    if (found->value("restored").toBool()) {
                        found->remove("restored");
                        for (const auto &key : {"body","file","bytes","media","fileEnvelope","stamp","time","reply"})
                            (*found)[key]=row.value(key);
                        const auto progress=row.value("progress").toInt();
                        if (found->value("mark")=="unknown" && progress!=0) {
                            (*found)["mark"]=progress>=3 ? "read" : progress==2 ? "double" :
                                             progress==1 ? "saved" : progress==-1 ? "expired" : "invalid";
                            (*found)["retry"]=false;
                            (*found)["resend"]=progress<0 && !row.value("fileEnvelope").toBool();
                            (*found)["pending"]=progress==1;
                            (*found)["delivered"]=progress>=2;
                            (*found)["read"]=progress>=3;
                        }
                    }
                    if (before) older.append(*found);
                    continue;
                }
                row["sender"]=mine ? nick : names.value(id,id);
                const auto progress=row.value("progress").toInt();
                if (mine) {
                    row["delivered"]=progress>=2;
                    row["read"]=progress>=3;
                    row["mark"]=progress>=3 ? "read" : progress==2 ? "double" : progress==1 ? "saved" :
                        progress==-1 ? "expired" : progress==-2 ? "invalid" : "unknown";
                    row["status"]=progress>=3 ? QStringLiteral("对方已读") : progress==2 ? QStringLiteral("对方设备已解密") :
                        progress==1 ? QStringLiteral("服务器已保存 · 等待对方解密") :
                        progress==-1 ? QStringLiteral("服务器密文已过期") :
                        progress==-2 ? QStringLiteral("对方设备已更换 · 旧密文失效") : QStringLiteral("等待确认");
                    row["resend"]=progress<0 && !row.value("fileEnvelope").toBool();
                }
                older.append(row);
            }
            if (before) return prepend(next,older);
            cursor=next;
            while (older.size()+history.size()>512) {
                auto it=std::find_if(history.begin(),history.end(),[&](const auto &item){
                    return item.value("account")!=id && !item.value("pending").toBool();
                });
                if (it==history.end())
                    it=std::find_if(history.begin(),history.end(),[](const auto &item){return !item.value("pending").toBool();});
                if (it==history.end()) break;
                history.erase(it);
            }
            history=older+history;
            if (before==0 && reading) seen();
            refresh();
        });
    });
}
void Panel::loadGroup(qint64 before,bool live,const QString &sent) {
    QMetaObject::invokeMethod(worker,[this,id=peer,before,live,sent,ticket=revision]{
        const auto page=wire->groupHistory(id,before,{},sent);
        QMetaObject::invokeMethod(this,[this,id,before,live,sent,page,ticket]{
            if (!roomSelected || peer!=id || ticket!=revision) return;
            if (before && pages.request!=before) return;
            if (before) pages.request=0;
            if (page.value("error").toBool()) {
                if (before) pages.hit.clear();
                report("group_history_unavailable");
                return;
            }
            const auto next=page.value("next").toLongLong();
            QList<QVariantMap> rows;
            for (const auto &value : page.value("rows").toList()) {
                auto row=value.toMap();
                fileRow(row);
                const auto sender=row.value("sender").toString();
                row["author"]=sender;
                row["sender"]=row.value("mine").toBool() ? nick : names.value(sender,QStringLiteral("群成员"));
                row["avatar"]=details.value(sender).value("avatar");
                auto entries=row.value("targets").toList();
                int decrypted=0, read=0, saved=0, failed=0, expired=0;
                for (auto &value : entries) {
                    auto item=value.toMap();
                    const auto account=item.value("account").toString();
                    const auto progress=item.value("progress").toInt();
                    decrypted+=progress>=2; read+=progress==3; saved+=progress==1; failed+=progress<0; expired+=progress==-1;
                    item["name"]=names.value(account,QStringLiteral("群成员"));
                    item["state"]=progress==3 ? QStringLiteral("已读") : progress==2 ? QStringLiteral("设备已解密") :
                        progress==1 ? QStringLiteral("服务器已保存 · 待送达") :
                        progress==-1 ? QStringLiteral("密文已过期") : progress==-2 ? QStringLiteral("设备已更换") :
                        progress==-3 ? QStringLiteral("群权限已撤销") : progress==-4 ? QStringLiteral("成员版本已变化") :
                        QStringLiteral("未确认");
                    if (row.value("fileEnvelope").toBool()) item["state"]=QStringLiteral("附件描述 · ")+item.value("state").toString();
                    value=item;
                }
                if (row.value("mine").toBool()) {
                    QStringList status{QStringLiteral("%1/%2 已解密").arg(decrypted).arg(entries.size())};
                    if (read) status.append(QStringLiteral("%1 已读").arg(read));
                    if (saved) status.append(QStringLiteral("%1 待送达").arg(saved));
                    if (failed) status.append(QStringLiteral("%1 失效").arg(failed));
                    const auto count=entries.size();
                    row["mark"]=!count ? "unknown" : failed ? (failed==expired ? "expired" : "invalid") : read==count ? "read" :
                        decrypted==count ? "double" : decrypted+saved==count ? "saved" : "unknown";
                    if (count>decrypted+saved+failed) status.append(QStringLiteral("%1 未确认").arg(count-decrypted-saved-failed));
                    row["status"]=status.join(QStringLiteral(" · "));
                    row["resend"]=failed>0 && !row.value("fileEnvelope").toBool();
                }
                row["targets"]=entries;
                rows.append(row);
            }
            if (before) return prepend(next,rows);
            if (!sent.isEmpty()) {
                if (!pages.open || rows.size()!=1) return;
                for (auto &row:pages.rows) if (row.value("mine").toBool() && row.value("id")==sent) {
                    row=rows.first();
                    refresh();
                    break;
                }
                return;
            }
            cursor=next;
            groupRows=std::move(rows);
            if (!suspended) cachedRoom=id;
            if (reading) seen();
            refresh(live);
        });
    });
}
QVariantMap Panel::excerpt(const QString &body,const QString &word) const {
    const auto text=body.simplified();
    const auto query=word.simplified();
    const auto pos=query.isEmpty() ? -1 : text.indexOf(query,0,Qt::CaseInsensitive);
    constexpr qsizetype limit=46;
    const auto left=qMax<qsizetype>(0,qMin<qsizetype>(12,limit-query.size()));
    auto start=qBound<qsizetype>(0,pos-left,qMax<qsizetype>(0,text.size()-limit));
    auto end=qMin(start+limit,text.size());
    if (start || end<text.size()) {
        QTextBoundaryFinder bounds(QTextBoundaryFinder::Grapheme,text);
        bounds.setPosition(start);
        if (!bounds.isAtBoundary()) start=bounds.toPreviousBoundary();
        bounds.setPosition(end);
        if (!bounds.isAtBoundary()) end=bounds.toNextBoundary();
    }
    auto sample=text.mid(start,end-start);
    if (start) sample.prepend(QChar(0x2026));
    if (end<text.size()) sample.append(QChar(0x2026));
    const auto from=pos<0 ? 0 : pos-start+(start ? 1 : 0);
    const auto to=pos<0 ? 0 : from+qMin(query.size(),end-pos);
    return {{"text",sample},{"from",from},{"to",to}};
}

int Panel::position(const QList<QVariantMap> &rows,const QVariantMap &hit) const {
    using namespace Qt::Literals::StringLiterals;
    int index=-1;
    for (qsizetype i=0;i<rows.size();++i) {
        const auto &row=rows.at(i);
        if (row.value(u"account"_s)!=peer || row.value(u"id"_s)!=hit.value(u"id"_s) ||
            row.value(u"mine"_s).toBool()!=hit.value(u"mine"_s).toBool() ||
            (roomSelected && row.value(u"author"_s)!=hit.value(u"author"_s))) continue;
        if (index!=-1 || (!hit.value(u"reference"_s).toBool() && row.value(u"body"_s)!=hit.value(u"body"_s))) return -1;
        index=int(i);
    }
    return index;
}

bool Panel::openHit(QString text,int index) {
    if (!accountMode || suspended || state!="online" || !completed || looking || searchFailed ||
        text.trimmed()!=term || term.isEmpty() || index<0 || index>=matches.size() || peer.isEmpty()) return false;
    const auto hit=matches.at(index).toMap();
    const auto id=hit.value("id").toString(), author=hit.value("author").toString();
    if (id.isEmpty() || author.isEmpty() || pages.request) return false;
    const auto current=position(timeline.formatted,hit);
    if (current>=0) {
        emit located(current,id,author,int(hit.value("body").toString().indexOf(term,0,Qt::CaseInsensitive)),int(term.size()));
        return true;
    }
    const auto before=hit.value("before").toLongLong();
    if (before<=0) return false;
    pages.hit=hit;
    pages.hit["word"]=term;
    pages.request=before;
    if (roomSelected) loadGroup(before);
    else load(before);
    return true;
}

void Panel::resetMatches() {
    looking=completed=searchFailed=false;
    term.clear();
    matches.clear();
    searchCursor=0;
}

void Panel::searchHistory(QString search,bool more) {
    search=search.trimmed();
    if (!accountMode || suspended || state!="online" || peer.isEmpty() || looking ||
        search.isEmpty() || search.size()>256 || (more && (!moreMatches() || term!=search))) return;
    if (!more) resetMatches();
    looking=true;
    searchFailed=false;
    term=search;
    const auto before=searchCursor;
    QMetaObject::invokeMethod(worker,[this,id=peer,search,before,group=roomSelected,ticket=revision]{
        if (suspended.load()) return;
        const auto page=group ? wire->groupHistory(id,before,search) : wire->historyPage(id,before,search);
        QMetaObject::invokeMethod(this,[this,id,search,page,group,ticket]{
            if (ticket!=revision || suspended || id!=peer || search!=term || roomSelected!=group) return;
            looking=false;
            searchFailed=page.value("error").toBool();
            if (searchFailed) report(group ? "group_history_unavailable" : "history_storage_unavailable");
            else {
                matches.clear();
                const auto rows=page.value("rows").toList();
                for (auto it=rows.crbegin(); it!=rows.crend(); ++it) {
                    auto row=it->toMap();
                    fileRow(row);
                    const bool mine=row.value("mine").toBool();
                    const auto author=mine ? profile.value("account").toString() :
                        group ? row.value("sender").toString() : id;
                    const auto label=mine ? nick : names.value(author,group ? QStringLiteral("群成员") : QStringLiteral("联系人"));
                    matches.append(QVariantMap{{"author",author},{"sender",label},{"mine",mine},
                        {"id",row.value("id")},{"before",row.value("before")},
                        {"avatar",mine ? profile.value("avatar") : details.value(author).value("avatar")},
                        {"time",row.value("time")},{"stamp",row.value("stamp")},
                        {"body",row.value("body")},{"file",row.value("file").toBool()}});
                }
                completed=true;
                searchCursor=page.value("next").toLongLong();
            }
            emit changed();
        });
    });
    emit changed();
}
void Panel::follow(QString source,QString author,QString id) {
    if (!accountMode || suspended || state!="online" || peer.isEmpty() || id.isEmpty() ||
        id==source || author.isEmpty() || pages.request) return;
    const auto &rows=timeline.formatted;
    const auto found=std::find_if(rows.cbegin(),rows.cend(),[&](const QVariantMap &row) {
        return row.value("account")==peer && row.value("id")==source &&
               row.value("author")==author && row.value("reply")==id;
    });
    if (found==rows.cend()) return;
    pages.request=-1;
    QMetaObject::invokeMethod(worker,[this,account=peer,group=roomSelected,ticket=revision,id]{
        const auto hit=suspended.load() ? QVariantMap{} : wire->reference(account,id,group);
        QMetaObject::invokeMethod(this,[this,account,group,ticket,id,hit]{
            if (account!=peer || group!=roomSelected || ticket!=revision || pages.request!=-1) return;
            pages.request=0;
            if (suspended) return;
            const auto before=hit.value("before").toLongLong();
            if (before<=0) return emit feedback("原消息不在本机，或无法唯一确定");
            const auto index=position(timeline.formatted,hit);
            if (index>=0) return emit located(index,id,hit.value("author").toString(),0,0);
            pages.hit=hit;
            pages.request=before;
            if (group) loadGroup(before);
            else load(before);
        });
    });
}

void Panel::erase(QString id,QString author) {
    if (!accountMode || suspended || state!="online" || peer.isEmpty() || id.isEmpty() || author.isEmpty() ||
        fileBusy || fileRetry || groupSubmitting) return;
    const auto account=peer;
    const bool group=roomSelected;
    const bool own=author==profile.value("account").toString();
    auto matches=[account,id,author,group,own](const QVariantMap &row) {
        return row.value("account")==account && row.value("id")==id &&
            row.value("mine").toBool()==own && (!group || row.value("author")==author);
    };
    const auto &rows=displayed();
    const auto found=std::find_if(rows.cbegin(),rows.cend(),matches);
    if (found==rows.cend() || found->value("pending").toBool() || (!own && !group && author!=account))
        return emit feedback("消息状态已变化，请稍后重试");
    QMetaObject::invokeMethod(worker,[this,account,id,author,group,matches]{
        const bool ok=!suspended.load() && wire->erase(account,id,author,group);
        QMetaObject::invokeMethod(this,[this,account,id,group,ok,matches]{
            if (!ok) { emit feedback("未能删除，请检查消息是否仍在发送"); return; }
            if (group) groupRows.removeIf(matches);
            else history.removeIf(matches);
            authenticatedFiles.remove(account+"/"+id);
            filePreviews.remove(account+"/"+id);
            filePreviews.remove(account+"/sent/"+id);
            if (peer==account && roomSelected==group) {
                ++revision;
                pages.request=0; pages.hit.clear();
                pages.rows.removeIf(matches);
                resetMatches();
                if (quoted==id) { quote.clear(); quoted.clear(); }
                if (detailId==id) { detailId.clear(); messageInfo.clear(); targets.clear(); }
                if (boundary==id) { boundary.clear(); incoming=0; }
            }
            refresh();
        });
    });
}

void Panel::clearHistory() {
    if (accountMode && !suspended && !peer.isEmpty()) clear(peer,roomSelected);
}
void Panel::clear(const QString &id,bool group) {
    QMetaObject::invokeMethod(worker,[this,id,group]{
        if (suspended.load()) return;
        const bool cleared=group ? wire->groupClear(id) : wire->historyClear(id);
        QMetaObject::invokeMethod(this,[this,id,cleared,group]{
            if (!cleared) { emit feedback("暂时无法删除聊天记录。"); return; }
            if (!group) history.removeIf([&](const auto &row){return row.value("account")==id && !row.value("pending").toBool();});
            if (group && cachedRoom==id) cachedRoom.clear();
            if (id==peer && roomSelected==group) {
                ++revision; pages={};
                if (group) groupRows.clear();
                cursor=0;
                resetMatches(); boundary.clear(); incoming=0;
                quote.clear(); quoted.clear();
            }
            const auto prefix=id+"/";
            authenticatedFiles.removeIf([&](const auto &key){return key.startsWith(prefix);});
            filePreviews.clear(prefix);
            refresh();
        });
    });
}
void Panel::logout() {
    queue.clear(); recipient.clear(); origin.clear(); fileMessage.clear(); fileStatus.clear();
    QMetaObject::invokeMethod(worker,[this]{
        wire->cancelFile();
        wire->logout();
    });
}
void Panel::select(QString id) {
    ++revision; pages={};
    boundary.clear();
    incoming=statistics.value(id).toMap().value("unread").toInt();
    detailId.clear(); messageInfo.clear(); targets.clear();
    roomSelected=false;
    peer=id; unread.remove(id); trust="loading"; encrypted=false; number.clear(); cursor=0;
    resetMatches(); quote.clear(); quoted.clear();
    refresh(); inspect(); load(0);
}
void Panel::selectGroup(QString id) {
    if (!rooms.contains(id)) return;
    ++revision; pages={};
    boundary.clear();
    incoming=groupStats.value(id).toMap().value("unread").toInt();
    roomSelected=true; peer=id; cursor=0; encrypted=false; trust.clear();
    if (cachedRoom!=id) { groupRows.clear(); cachedRoom.clear(); }
    resetMatches(); quote.clear(); quoted.clear(); targets.clear(); messageInfo.clear(); detailId.clear(); notice.clear();
    refresh(); loadGroup(0);
    QMetaObject::invokeMethod(worker,[this,id]{ wire->syncGroup(id); });
}
void Panel::prepareGroup() {
    QMetaObject::invokeMethod(worker,[this]{
        const auto list=wire->invitees();
        QMetaObject::invokeMethod(this,[this,list]{
            if (!suspended && state=="online") emit candidates(list);
        });
    });
}

QString Panel::groupIssue(QString name,QString avatar) const {
    static const QRegularExpression control(QStringLiteral("[\\p{Cc}\\p{Cf}\\p{Zl}\\p{Zp}]"));
    if (name.trimmed().toUtf8().size()>96 || name.trimmed().contains(control))
        return "群名称过长或含特殊字符，请换一个。";
    if (avatar.toUtf8().size()>24 || avatar.contains(control))
        return "头像符号过长或含特殊字符，请换一个。";
    return {};
}

void Panel::createGroup(QString name,QString avatar,QStringList accounts) {
    if (roomsAvailable) QMetaObject::invokeMethod(worker,[this,name,avatar,accounts]{
        wire->groupCreate(name.trimmed(),avatar,accounts);
    });
}
void Panel::groupAction(QString action,QString target,QString name,QString avatar) {
    if (roomSelected && roomsAvailable) QMetaObject::invokeMethod(worker,[this,id=peer,action,target,name,avatar]{
        if (action=="sync") wire->syncGroup(id);
        else wire->groupAction(id,action,target,name.trimmed(),avatar);
    });
}
void Panel::groupDetails(QString id) {
    detailId=id;
    describe();
    emit changed();
}
void Panel::describe() {
    targets.clear();
    messageInfo.clear();
    if (detailId.isEmpty() || peer.isEmpty() || suspended || state!="online") return;
    for (const auto &row : displayed()) {
        if (row.value("account")!=peer || !row.value("mine").toBool() || row.value("id")!=detailId) continue;
        const auto stamp=row.value("stamp").toLongLong();
        const auto mark=row.value("mark","sending").toString();
        const auto time=stamp>0 ? QDateTime::fromMSecsSinceEpoch(stamp).toString("yyyy/M/d HH:mm") : QString{};
        messageInfo={{"sent",time},{"mark",mark},{"group",roomSelected},{"file",row.value("fileEnvelope").toBool()},
                     {"delivered",mark=="double" || mark=="read"},{"read",mark=="read"}};
        if (!roomSelected) return;
        const auto entries=row.value("targets").toList();
        QVariantList counts{0,0,0,0};
        for (const auto &value:entries) {
            auto item=value.toMap();
            const auto account=item.value("account").toString();
            const auto progress=item.value("progress").toInt();
            const auto name=names.value(account);
            item["name"]=name.isEmpty() || name==account ? QStringLiteral("成员 %1").arg(targets.size()+1) : name;
            const auto contact=details.value(account);
            item["avatar"]=contact.value("avatar");
            item["username"]=contact.value("username").toString();
            const int rank=progress==3 ? 0 : progress==2 ? 1 : progress>=0 ? 2 : 3;
            item["rank"]=rank;
            counts[rank]=counts[rank].toInt()+1;
            item["state"]=progress>1 ? QString{} : progress==1 ? QStringLiteral("已发送") :
                          progress==0 ? QStringLiteral("等待确认") : progress==-1 ? QStringLiteral("消息已过期") :
                          progress==-2 ? QStringLiteral("设备已更换") : progress==-3 ? QStringLiteral("群权限已取消") :
                          progress==-4 ? QStringLiteral("群成员已变化") : QStringLiteral("未能送达");
            targets.append(item);
        }
        messageInfo["counts"]=counts;
        std::stable_sort(targets.begin(),targets.end(),[](const auto &left,const auto &right) {
            return left.toMap().value("rank").toInt()<right.toMap().value("rank").toInt();
        });
        return;
    }
}
void Panel::retryTarget(QString id) {
    QMetaObject::invokeMethod(worker,[this,id]{ if (!wire->retryGroup(id)) emit wire->notice("retry_unavailable"); });
}
void Panel::inspect() {
    const auto id=peer;
    if (id.isEmpty() || state!="online" || roomSelected) return;
    QMetaObject::invokeMethod(worker,[this,id]{
        const auto status=wire->trust(id), digits=wire->number(id);
        const bool live=wire->session(id);
        QMetaObject::invokeMethod(this,[this,id,status,digits,live]{
            if (peer!=id || state!="online" || roomSelected) return;
            trust=status; number=digits; encrypted=live && used.contains(id); refresh();
        });
    });
}
void Panel::accept() {
    QMetaObject::invokeMethod(worker,[this,id=peer]{if (!wire->accept(id)) emit wire->notice("identity_rejected");});
}
void Panel::fingerprint(QString account,QString digits) {
    if (account!=peer || number!=digits || roomSelected || state!="online") return;
    QMetaObject::invokeMethod(worker,[this,account,digits]{
        const auto png=Privacy::code(wire->scan(account,digits));
        emit codeReady(account,digits,png.isEmpty() ? QString{} :
            QStringLiteral("data:image/png;base64,")+QString::fromLatin1(png.toBase64()));
    });
}
void Panel::compare(QString account,QString digits,QUrl path,bool independent) {
    if (!independent || !path.isLocalFile() || !path.host().isEmpty() || account!=peer ||
        number!=digits || roomSelected || state!="online") return emit compared(account,digits,false);
    QMetaObject::invokeMethod(worker,[this,account,digits,path]{
        const auto bytes=Privacy::decode(path.toLocalFile());
        emit compared(account,digits,wire->compare(account,digits,bytes));
    });
}
void Panel::verify(QString digits) {
    QMetaObject::invokeMethod(worker,[this,id=peer,digits]{
        if (!wire->verify(id,digits)) emit wire->notice("number_mismatch");
        else QMetaObject::invokeMethod(this,&Panel::identitiesChanged,Qt::QueuedConnection);
    });
}
void Panel::retry(QString id) {
    for (const auto &row : std::as_const(history)) if (row.value("id")==id && row.value("account")==peer) {
        const auto body=row.value("body").toString();
        const bool draft=row.value("draft").toBool() && !row.value("fileEnvelope").toBool();
        const auto reply=row.value("reply").toString();
        QMetaObject::invokeMethod(worker,[this,account=peer,id,body,draft,reply]{
            if (wire->retry(account,id)) return;
            if (draft && !wire->pendingMessages().contains(id)) wire->send(account,body,id,reply);
            else emit wire->notice("retry_unavailable");
        });
        return;
    }
}
bool Panel::room() {
    if (history.size()<512) return true;
    for (auto it=history.begin(); it!=history.end(); ++it) if (!it->value("pending").toBool()) {
        history.erase(it); return true;
    }
    emit feedback("待发送的消息太多，请先检查未发出的消息。"); return false;
}
void Panel::append(QString account,QVariantMap row) {
    if (!room()) return;
    fileRow(row);
    const auto now=QDateTime::currentDateTime();
    row["account"]=account;
    if (!row.value("restored").toBool()) {
        row["stamp"]=now.toMSecsSinceEpoch();
        row["time"]=now.toString("HH:mm:ss");
    }
    const bool live=peer==account && !roomSelected && !suspended;
    history.append(row);
    refresh(live);
}
bool Panel::fitsMessage(const QString &text) const {
    constexpr qsizetype limit=8192;
    // 普通短句无须在每次按键时转换编码。
    return text.size()<=limit/3 || (text.size()<=limit && text.toUtf8().size()<=limit);
}

bool Panel::send(QString body) {
    if (Attachment::encoded(body)) { emit feedback("请通过附件按钮发送文件。"); return false; }
    if (!fitsMessage(body)) { emit feedback("消息太长，请分几条发送。"); return false; }
    if (roomSelected) {
        if (groupSubmitting || !group().value("canSend").toBool() || body.trimmed().isEmpty()) return false;
        groupSubmitting=true;
        QMetaObject::invokeMethod(worker,[this,id=peer,body,reply=quoted]{
            const bool ok=!wire->sendGroup(id,body,reply).isEmpty();
            QMetaObject::invokeMethod(this,[this,id,body,ok]{
                groupSubmitting=false;
                if (roomSelected && peer==id && ok) { quote.clear(); quoted.clear(); emit changed(); }
                emit groupSent(id,body,ok);
            });
        });
        return false;
    }
    if (!submit(body,quoted)) return false;
    quote.clear(); quoted.clear(); emit changed(); return true;
}

QString Panel::destination() const {
    if (state!="online" || !filesAvailable || peer.isEmpty()) return {};
    if (roomSelected) {
        const auto room=group();
        if (!room.value("canSend").toBool()) return {};
        return "g/"+peer+"/"+room.value("epoch").toString();
    }
    return trust=="verified" && !number.isEmpty() ? "p/"+peer+"/"+number : QString{};
}

QString Panel::checkFiles(const QList<QUrl> &urls) const {
    if (urls.isEmpty() || urls.size()>20) return "请一次选择 1 至 20 个文件";
    for (const auto &url : urls) {
        if (!url.isLocalFile() || !url.host().isEmpty()) return "仅支持本地文件";
        QFileInfo file(url.toLocalFile());
        if (!file.isFile() || file.isSymLink() || !file.isReadable() || suggestion(file.fileName()).isEmpty())
            return "请选择可读取的普通文件，不能拖入文件夹或链接";
        if (file.size()>Attachment::limit) return "单个文件不能超过 100 MiB";
    }
    return {};
}

void Panel::submitFiles(const QList<QUrl> &urls,const QString &target) {
    if (fileBusy || fileRetry || !queue.isEmpty()) return;
    origin.clear();
    fileStatus=checkFiles(urls);
    if (target.isEmpty() || target!=destination()) fileStatus="收件人或设备已变化，请重新选择。";
    if (!fileStatus.isEmpty()) { emit changed(); return; }
    recipient=target;
    queue=urls;
    advance();
}

void Panel::advance() {
    if (queue.isEmpty()) return;
    if (recipient!=destination()) {
        queue.clear();
        fileStatus="收件人已变化，其余文件已停止发送。";
        emit changed();
        return;
    }
    sendFile(queue.takeFirst());
}

void Panel::startFile(const QString &text) {
    // 来源只用于显示，收件人仍由原发送流程核对。
    origin=selection();
    fraction=-1;
    fileBusy=true;
    fileStatus=text;
    emit changed();
}

void Panel::sendFile(const QUrl &source) {
    if (!filesAvailable || fileBusy || fileRetry || peer.isEmpty() || !source.isLocalFile()) return;
    startFile(QStringLiteral("正在准备附件"));
    QMetaObject::invokeMethod(worker,[this,id=peer,group=roomSelected,path=source.toLocalFile(),target=destination()]{
        bool matches=false;
        if (group) {
            const auto snapshot=wire->groupAttachment(id);
            matches=snapshot && target=="g/"+id+"/"+QString::number(snapshot->context.epoch);
        } else matches=wire->trust(id)=="verified" && target=="p/"+id+"/"+wire->number(id);
        if (!matches) { emit wire->fileComplete({},"blob_identity_changed"); return; }
        if (!wire->sendFile(id,group,path)) emit wire->fileComplete({},"blob_unavailable");
    });
}

void Panel::saveFile(QString id,const QUrl &target) {
    if (!filesAvailable || fileBusy || fileRetry || peer.isEmpty() || !target.isLocalFile()) return;
    fileMessage=peer+"/"+id;
    startFile(QStringLiteral("正在准备下载"));
    QMetaObject::invokeMethod(worker,[this,id=std::move(id),room=peer,group=roomSelected,path=target.toLocalFile()]{
        if (!wire->saveFile(room,group,id,path)) emit wire->fileComplete({},"blob_export");
    });
}

void Panel::cancelFile() {
    queue.clear();
    QMetaObject::invokeMethod(worker,[this]{ wire->cancelFile(); });
}

void Panel::retryFile() {
    if (!fileRetry || !filesAvailable || fileBusy) return;
    QMetaObject::invokeMethod(worker,[this]{
        if (!wire->retryFile()) emit wire->fileComplete("retry","blob_unavailable");
    });
}
bool Panel::resend(QString id,qint64 version) {
    if (state!="online" || suspended || id.isEmpty()) return false;
    if (roomSelected) {
        const auto current=group();
        if (!current.value("canSend").toBool() || version<=0 || version!=current.value("epoch").toLongLong()) return false;
        for (const auto &row : displayed()) if (row.value("account")==peer && row.value("mine").toBool() &&
                row.value("id")==id && row.value("resend").toBool() && !row.value("fileEnvelope").toBool()) {
            const auto text=row.value("body").toString(), reply=row.value("reply").toString();
            QMetaObject::invokeMethod(worker,[this,room=peer,version,text,reply]{
                wire->resendGroup(room,version,text,reply);
            });
            return true;
        }
        return false;
    }
    if (version) return false;
    for (const auto &row : displayed())
        if (row.value("account")==peer && row.value("mine").toBool() && row.value("id")==id && row.value("resend").toBool())
            return submit(row.value("body").toString(),row.value("reply").toString());
    return false;
}
bool Panel::submit(const QString &body,const QString &reply) {
    if (std::count_if(history.cbegin(),history.cend(),[](const auto &row){return row.value("pending").toBool();})>=128) {
        emit feedback("待发送的消息太多，请稍后再试。"); return false;
    }
    if (state!="online" || !(accountMode ? details.contains(peer) : online.contains(peer)) || (trust!="unverified" && trust!="verified") ||
        body.trimmed().isEmpty() || !fitsMessage(body) || !room()) return false;
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    notice.clear();
    append(peer,{{"id",id},{"mine",true},{"sender",nick},{"body",body},{"reply",reply},{"status","等待确认"},{"pending",true},{"mark","sending"}});
    QMetaObject::invokeMethod(worker,[this,account=peer,id,body,reply]{wire->send(account,body,id,reply);});
    return true;
}
void Panel::filter(QString text,QString scope) {
    if (!scope.isEmpty() && scope!="unread" && scope!="groups" && scope!="muted") return;
    const auto query=text.trimmed();
    if (needle==query && section==scope) return;
    needle=query;
    section=scope;
    list();
}

QVariantMap Panel::filtered(QString text,int index) const {
    if (!accountMode || suspended || state!="online" || needle.isEmpty() || needle!=text.trimmed() ||
        index<0 || index>=inbox.rowCount()) return {};
    return inbox.data(inbox.index(index),Qt::UserRole).toMap();
}

void Panel::list() {
    using namespace Qt::Literals::StringLiterals;
    if (needle.isEmpty() && section.isEmpty()) return inbox.reconcile(catalog);
    QList<QVariantMap> hits;
    const bool handle=needle.startsWith(u'@');
    const auto term=handle ? needle.mid(1) : needle;
    for (const auto &row:std::as_const(catalog)) {
        if ((section==u"unread"_s && row.value(u"unread"_s).toInt()<=0) ||
            (section==u"groups"_s && !row.value(u"group"_s).toBool()) ||
            (section==u"muted"_s && !row.value(u"muted"_s).toBool())) continue;
        const auto user=row.value(u"username"_s).toString();
        if (needle.isEmpty() || (!handle && row.value(u"name"_s).toString().contains(term,Qt::CaseInsensitive)) ||
            (!user.isEmpty() && user.contains(term,Qt::CaseInsensitive))) hits.append(row);
    }
    inbox.reconcile(hits);
}

void Panel::refresh(bool live) {
    using namespace Qt::Literals::StringLiterals;
    if (accountMode && state=="offline") {
        timeline={}; catalog.clear();
        feed.replace({}); inbox.replace({}); roster.replace({});
        emit changed();
        return;
    }
    QSet<QString> retained(details.keyBegin(),details.keyEnd());
    for (auto it=statistics.constBegin(); it!=statistics.constEnd(); ++it) retained.insert(it.key());
    QList<QVariantMap> visible, people;
    if (!roomSelected) visible.reserve(history.size());
    QHash<QString,QString> marks;
    for (const auto &row : std::as_const(history)) {
        const auto account=row.value(u"account"_s).toString(); retained.insert(account);
        if (!roomSelected && account==peer) visible.append(row);
        if (row.value(u"mine"_s).toBool() && row.contains(u"mark"_s) &&
            row.value(u"id"_s)==statistics.value(account).toMap().value(u"message"_s))
            marks.insert(account,row.value(u"mark"_s).toString());
    }
    for (auto it=names.begin(); it!=names.end();) {
        if (!retained.contains(it.key())) { unread.remove(it.key()); it=names.erase(it); } else ++it;
    }
    people.reserve(retained.size());
    for (const auto &id : retained) {
        const auto status=statistics.value(id).toMap();
        const auto contact=details.value(id);
        people.append({{u"account"_s,id},{u"name"_s,names.value(id,id)},{u"online"_s,online.contains(id)},
                       {u"avatar"_s,contact.value(u"avatar"_s)},{u"username"_s,contact.value(u"username"_s)},
                       {u"unread"_s,accountMode ? status.value(u"unread"_s).toInt() : unread.value(id)},
                       {u"pinned"_s,status.value(u"pinned"_s)},{u"muted"_s,status.value(u"muted"_s)},{u"last"_s,status.value(u"last"_s)}});
    }
    arrange(people,u"name"_s);
    auto rows=roomSelected ? groupRows : visible;
    if (pages.open) {
        updatePages(rows);
        rows=pages.rows;
    }
    for (auto &row : rows) if (row.value(u"fileEnvelope"_s).toBool()) {
        if (row.value(u"mine"_s).toBool()) row[u"status"_s]=QStringLiteral("附件描述 · ")+row.value(u"status"_s).toString();
        const auto key=peer+"/"+row.value(u"id"_s).toString();
        const bool verified=authenticatedFiles.contains(key);
        const auto photo=verified ? filePreviews.value(key) : row.value(u"mine"_s).toBool() ?
            filePreviews.value(peer+u"/sent/"_s+row.value(u"id"_s).toString()) : Previews::Link{};
        row[u"fileVerified"_s]=verified;
        row[u"fileLocal"_s]=!verified && !photo.source.isEmpty();
        row[u"filePreview"_s]=verified ? photo.data : QString{};
        row[u"fileSource"_s]=photo.source;
        if (!photo.size.isEmpty()) row[u"fileSize"_s]=photo.size;
    }
    QList<QVariantMap> items;
    items.reserve(people.size()+rooms.size());
    const auto owner=profile.value(u"account"_s).toString();
    auto include=[&](QVariantMap row,bool group) {
        const auto id=row.value(group ? u"room"_s : u"account"_s).toString();
        const auto stats=(group ? groupStats : statistics).value(id).toMap();
        row[u"key"_s]=(group ? "g/" : "p/")+id;
        row[u"group"_s]=group;
        row[u"selected"_s]=roomSelected==group && peer==id;
        row[u"security"_s]=group ? (row.value(u"canSend"_s).toBool() ? "verified" : "check") :
            (row.value(u"selected"_s).toBool() ? trust : QStringLiteral("unknown"));
        const auto author=stats.value(u"author"_s).toString();
        if (group && !author.isEmpty())
            row[u"author"_s]=author==owner ? QStringLiteral("我") : names.value(author,QStringLiteral("群成员"));
        row[u"preview"_s]=stats.value(u"preview"_s).toString();
        if (stats.contains(u"kind"_s)) {
            row[u"kind"_s]=stats.value(u"kind"_s);
            row[u"filename"_s]=stats.value(u"filename"_s);
        }
        if (group && !row.contains(u"faces"_s)) row[u"faces"_s]=faces(row);
        const auto message=stats.value(u"message"_s).toString();
        if (!message.isEmpty()) {
            const int progress=stats.value(u"progress"_s).toInt();
            row[u"mark"_s]=progress>=3 ? "read" : progress==2 ? "double" : progress==1 ? "saved" :
                progress<0 ? (progress==-1 ? "expired" : "invalid") : "unknown";
            if (!group && marks.contains(id)) row[u"mark"_s]=marks.value(id);
        }
        items.append(row);
    };
    for (const auto &row : std::as_const(people)) include(row,false);
    for (const auto &room : groups()) include(room.toMap(),true);
    arrange(items,u"key"_s);
    catalog=std::move(items);
    list();
    roster.replace(people);
    if (incoming>0 && boundary.isEmpty()) {
        int left=incoming;
        for (auto it=rows.crbegin();it!=rows.crend();++it)
            if (!it->value("mine").toBool() && --left==0) {
                boundary=it->value("id").toString();
                break;
            }
    }
    if (!detailId.isEmpty()) describe();
    present(std::move(rows),live && !suspended);
    emit changed();
}

void Panel::citations(QList<QVariantMap> &rows) const {
    using namespace Qt::Literals::StringLiterals;
    QList<qsizetype> links;
    QHash<QString,qsizetype> sources;
    for (qsizetype i=0;i<rows.size();++i) {
        const auto &row=rows.at(i);
        if (!row.contains(u"reply"_s)) continue;
        const auto id=row.value(u"reply"_s).toString();
        if (id.isEmpty()) continue;
        links.append(i);
        sources.insert(id,-1);
    }
    if (links.isEmpty()) return;
    // 引用只提供消息编号，出现同号时不能推断发送者。
    for (qsizetype i=0;i<rows.size();++i) {
        auto it=sources.find(rows.at(i).value(u"id"_s).toString());
        if (it!=sources.end()) it.value()=it.value()==-1 ? i : -2;
    }
    for (auto i:std::as_const(links)) {
        const auto &row=rows.at(i);
        const auto index=sources.value(row.value(u"reply"_s).toString(),-1);
        if (index<0 || index==i) {
            if (row.contains(u"citation"_s)) rows[i].remove(u"citation"_s);
            continue;
        }
        const auto &source=rows.at(index);
        const QVariantMap citation{{u"index"_s,index},{u"author"_s,source.value(u"author"_s)},
            {u"name"_s,senderName(source)},{u"text"_s,source.value(u"body"_s).toString().simplified().left(120)}};
        if (row.value(u"citation"_s)!=citation) rows[i][u"citation"_s]=citation;
    }
}

// 只变更一条消息的状态时，复用已有的分组、日期和引用。
bool Panel::receipt(const QList<QVariantMap> &rows,qsizetype index) {
    using namespace Qt::Literals::StringLiterals;
    const auto &next=rows.at(index);
    auto copy=[&next](QVariantMap &row){
        for (const auto &key:{u"mark"_s,u"status"_s,u"delivered"_s,u"read"_s,u"pending"_s,u"retry"_s,u"resend"_s}) {
            const auto field=next.constFind(key);
            if (field==next.cend()) row.remove(key);
            else row.insert(key,*field);
        }
    };
    auto before=timeline.source.at(index);
    copy(before);
    if (before!=next || !std::equal(rows.cbegin()+index+1,rows.cend(),timeline.source.cbegin()+index+1)) return false;
    timeline.source=rows;
    auto &item=timeline.formatted[index];
    copy(item);
    feed.update(int(index),item);
    return true;
}

void Panel::present(QList<QVariantMap> rows,bool live) {
    using namespace Qt::Literals::StringLiterals;
    const auto today=QDate::currentDate();
    const auto target=selection();
    const auto owner=profile.value(u"account"_s).toString();
    const auto person=roomSelected ? QString{} : names.value(peer);
    qsizetype keep=0;
    if (timeline.day==today && timeline.target==target && timeline.person==person &&
        timeline.owner==owner && timeline.divider==boundary) {
        const auto common=std::min(rows.size(),timeline.source.size());
        while (keep<common && rows.at(keep)==timeline.source.at(keep)) ++keep;
        if (rows.size()==timeline.source.size()) {
            if (keep==common) return;
            if (receipt(rows,keep)) return;
        }
    }
    // 连续消息的第一条变化也会改变上一条的圆角。
    if (keep>0) --keep;
    const auto source=rows;
    for (qsizetype i=0;i<keep;++i) rows[i]=timeline.formatted.at(i);
    auto start=today.startOfDay().toMSecsSinceEpoch();
    auto end=today.addDays(1).startOfDay().toMSecsSinceEpoch();
    auto bucket=today;
    QDate day;
    qint64 last=0;
    QString author;
    bool outgoing=false;
    if (keep) {
        const auto &prev=rows.at(keep-1);
        last=prev.value(u"stamp"_s).toLongLong();
        day=last>0 ? QDateTime::fromMSecsSinceEpoch(last).date() : today;
        author=prev.value(u"author"_s).toString();
        outgoing=prev.value(u"mine"_s).toBool();
    }
    for (qsizetype i=keep;i<rows.size();++i) {
        auto &row=rows[i];
        const auto stamp=row.value(u"stamp"_s).toLongLong();
        if (stamp>0 && (stamp<start || stamp>=end)) {
            bucket=QDateTime::fromMSecsSinceEpoch(stamp).date();
            start=bucket.startOfDay().toMSecsSinceEpoch();
            end=bucket.addDays(1).startOfDay().toMSecsSinceEpoch();
        }
        const auto date=stamp>0 ? bucket : today;
        const bool mine=row.value(u"mine"_s).toBool();
        if (!roomSelected) row[u"author"_s]=mine ? owner : peer;
        const auto writer=row.value(u"author"_s).toString();
        const bool first=!boundary.isEmpty() && row.value(u"id"_s)==boundary;
        const bool join=!first && day==date && author==writer && mine==outgoing &&
            last>0 && stamp>=last && stamp-last<=180000;
        if (day!=date) {
            row[u"divider"_s]=date==today ? QStringLiteral("今天") :
                date==today.addDays(-1) ? QStringLiteral("昨天") :
                date.toString(date.year()==today.year() ? "M月d日" : "yyyy年M月d日");
        }
        row[u"boundary"_s]=first;
        row[u"byline"_s]=!join;
        row[u"joinedAbove"_s]=join;
        row[u"joinedBelow"_s]=false;
        if (join) rows[i-1][u"joinedBelow"_s]=true;
        day=date;
        last=stamp;
        author=writer;
        outgoing=mine;
    }
    citations(rows);
    timeline={today,target,owner,boundary,person,source,rows};
    feed.present(rows,live);
}
