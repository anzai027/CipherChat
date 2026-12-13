#include "device.h"
#include "attachment.h"
#include "timing.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QRandomGenerator>

namespace {
using Error = CryptoEngine::Error;
using Result = CryptoEngine::Result;

QString label(const CryptoEngine::Endpoint &peer) {
    return peer.account.toString(QUuid::WithoutBraces) + "/" + QString::number(peer.device);
}

QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
Result failed(Error error = Error::Invalid) { return {error, {}}; }
}

Device::Device(const QString &path) : vault(path) {
    QByteArray bytes;
    const auto status = vault.load(bytes);
    if (status == Vault::Status::Missing) {
        const timing::Scope measure(timing::Step::Account);
        local = {QUuid::createUuid(), quint8(QRandomGenerator::system()->bounded(1, 128))};
        active = persist();
    } else if (status == Vault::Status::Ok) {
        const auto record = QJsonDocument::fromJson(bytes).object();
        local.account = QUuid(record.value("account").toString());
        const int device = record.value("device").toInt();
        if (record.value("version") != 1 || local.account.isNull() || device < 1 || device > 127 ||
            !record.value("queue").isObject()) return;
        local.device = quint8(device);
        receipts = record.value("receipts").toObject();
        for (const auto &entry : record.value("order").toArray()) order.append(entry.toString());
        bindings = record.value("bindings").toObject();
        verifiedNumbers = record.value("verified").toObject();
        queue = record.value("queue").toObject();
        journal = record.value("journal").toObject();
        invalidated = record.value("invalidated").toObject();
        registered = record.value("registered").toBool();
        active = engine.restore(QByteArray::fromBase64(record.value("engine").toString().toLatin1())).ok();
    }
}

bool Device::persist() {
    const timing::Scope measure(timing::Step::Persist);
    const auto snapshot = engine.save();
    if (!snapshot.ok()) return false;
    QJsonObject record{{"version", 1}, {"account", token(local.account)}, {"device", local.device}, {"registered",registered},
                       {"engine", QString::fromLatin1(snapshot.data.toBase64())}, {"queue", queue}, {"verified", verifiedNumbers}, {"bindings",bindings},{"receipts",receipts},{"order",QJsonArray::fromStringList(order)},{"journal",journal}};
    if (!invalidated.isEmpty()) record.insert("invalidated",invalidated);
    if (vault.save(QJsonDocument(record).toJson(QJsonDocument::Compact)) != Vault::Status::Ok) return false;
    retired=false;
    return true;
}

Device::Result Device::change(const std::function<Result()> &operation) {
    if (!active) return failed(Error::Internal);
    auto result = operation();
    if (result.ok() && !persist()) {
        active = false;
        return failed(Error::Internal);
    }
    return result;
}

Device::Result Device::select(const CryptoEngine::Endpoint &peer) {
    return active ? engine.select(local, peer) : failed(Error::Internal);
}
Device::Result Device::identity() { return active ? engine.identity() : failed(Error::Internal); }
bool Device::adopt(const QUuid &account) {
    if (!active || account.isNull() || registered || !queue.isEmpty() || !bindings.isEmpty() || !journal.isEmpty())
        return false;
    const auto snapshot=engine.save();
    if (!snapshot.ok() || QJsonDocument::fromJson(snapshot.data).object().value("version")!=1) return false;
    local.account=account;
    if (!persist()) active=false;
    return active;
}
bool Device::registerAccount() {
    if (!active || registered) return active;
    const timing::Scope measure(timing::Step::Account);
    registered=true;
    if (!persist()) active=false;
    return active;
}
Device::Result Device::maintain() {
    if (!active) return failed(Error::Internal);
    auto result=engine.maintain();
    if (!result.ok()) return result;
    const auto data=QJsonDocument::fromJson(result.data).array();
    if (data.size()!=3 || !data.first().isBool() || (data.first().toBool() && !persist())) {
        active=false;
        return failed(Error::Internal);
    }
    return result;
}
Device::Result Device::issue() {
    const timing::Scope measure(timing::Step::Stock);
    return change([&] { return engine.issue(); });
}
Device::Result Device::trust(const CryptoEngine::Endpoint &peer, const QByteArray &key) {
    if (check(peer,key) == "changed") return failed(Error::Identity);
    const timing::Scope measure(timing::Step::Trust);
    return change([&] {
        auto r = select(peer);
        if (r.ok()) r = engine.trust(key);
        if (r.ok()) bindings.insert(token(peer.account), QJsonObject{{"device",peer.device},{"key",QString::fromLatin1(key.toBase64())}});
        return r;
    });
}
bool Device::replace(const CryptoEngine::Endpoint &peer,const QByteArray &key) {
    if (!active || check(peer,key)!="changed") return false;
    const auto account=token(peer.account);
    const auto old=CryptoEngine::Endpoint{peer.account,quint8(bindings.value(account).toObject().value("device").toInt())};
    return change([&]{
        auto result=select(old);
        if (result.ok()) result=engine.reset();
        if (result.ok()) result=select(peer);
        if (result.ok()) result=engine.trust(key);
        if (!result.ok()) { active=false; return result; }
        for (const auto &id : queue.keys())
            if (queue.value(id).toObject().value("to").toString().startsWith(account+"/")) queue.remove(id);
        for (const auto &id : receipts.keys()) if (id.startsWith(account+"/")) { receipts.remove(id); order.removeAll(id); }
        for (const auto &id : invalidated.keys())
            if (invalidated.value(id).toString().startsWith(account+"/")) invalidated.remove(id);
        verifiedNumbers.remove(label(old));
        verifiedNumbers.remove(label(peer));
        bindings.insert(account,QJsonObject{{"device",peer.device},{"key",QString::fromLatin1(key.toBase64())}});
        return result;
    }).ok();
}
Device::Result Device::scan(const CryptoEngine::Endpoint &peer,const QByteArray &bytes) {
    auto status=select(peer);
    if (!status.ok()) return status;
    return bytes.isEmpty() ? engine.scan() : engine.compare(bytes);
}
Device::Result Device::number(const CryptoEngine::Endpoint &peer) {
    auto r = select(peer);
    return r.ok() ? engine.fingerprint() : r;
}
Device::Result Device::establish(const CryptoEngine::Endpoint &peer, const QByteArray &bundle) {
    const timing::Scope measure(timing::Step::Session);
    return change([&] { auto r = select(peer); return r.ok() ? engine.establish(bundle) : r; });
}

void Device::record(const CryptoEngine::Endpoint &peer,const QUuid &id,bool mine,const QByteArray &body,const QString &reply) {
    const auto account=token(peer.account), message=token(id);
    journal.insert(account+"/"+message+(mine ? "/sent" : "/received"),
                   QJsonObject{{"peer",account},{"id",message},{"mine",mine},{"body",QString::fromUtf8(body)},{"reply",reply}});
}

bool Device::Group::valid() const {
    return !room.isNull() && !message.isNull() && epoch > 0 && epoch <= 4096 && head.size() == 32;
}
QJsonArray Device::Group::encode() const {
    return {"cipherchat/group/message/1", token(room), token(message), epoch,
            QString::fromLatin1(head.toHex())};
}
std::optional<Device::Group> Device::Group::decode(const QJsonArray &row) {
    if (row.size()!=5) return {};
    Group group{QUuid(row.at(1).toString()),QUuid(row.at(2).toString()),row.at(3).toInteger(),
                QByteArray::fromHex(row.at(4).toString().toLatin1())};
    return group.valid() && group.encode()==row ? std::optional{group} : std::nullopt;
}
QJsonObject Device::archived() const {
    QJsonObject rows;
    if (active) for (auto row = journal.constBegin(); row != journal.constEnd(); ++row) {
        if (!row.value().toObject().contains("group")) rows.insert(row.key(), row.value());
    }
    return rows;
}
QJsonObject Device::groupArchive() const {
    QJsonObject rows;
    if (active) for (auto row = journal.constBegin(); row != journal.constEnd(); ++row) {
        if (row.value().toObject().contains("group")) rows.insert(row.key(), row.value());
    }
    return rows;
}
void Device::recordGroup(const CryptoEngine::Endpoint &peer,const QUuid &id,const Group &group,
                         const QByteArray &body,const QString &reply) {
    journal.insert(label(peer)+"/"+token(id)+"/group",
        QJsonObject{{"group",group.encode()},{"peer",label(peer)},{"id",token(id)},
                    {"body",QString::fromUtf8(body)},{"reply",reply}});
}

void Device::forget(const QString &entry) {
    const timing::Scope measure(timing::Step::RetireJournal);
    journal.remove(entry);
    retired=true;
}

bool Device::checkpoint() {
    if (active && retired && !persist()) active=false;
    return active;
}
void Device::recordProgress(const CryptoEngine::Endpoint &peer,const QUuid &id,int progress) {
    const auto account=token(peer.account), message=token(id);
    journal.insert(account+"/"+message+"/status",QJsonObject{{"peer",account},{"id",message},{"progress",progress}});
}

QUuid Device::markRead(const CryptoEngine::Endpoint &peer,const QUuid &original) {
    return markRead(peer,original,nullptr);
}

QUuid Device::markGroupRead(const CryptoEngine::Endpoint &peer,const QUuid &original,const Group &group) {
    return group.valid() ? markRead(peer,original,&group) : QUuid{};
}

QUuid Device::markRead(const CryptoEngine::Endpoint &peer,const QUuid &original,const Group *group) {
    if (!active || original.isNull()) return {};
    const auto target=label(peer), message=token(original);
    const QJsonValue context=group ? QJsonValue(group->encode()) : QJsonValue(QJsonValue::Undefined);
    for (auto it=queue.constBegin(); it!=queue.constEnd(); ++it) {
        const auto row=it.value().toObject();
        if (row.value("to")==target && row.value("read")==message && row.value("group")==context) return QUuid(it.key());
    }
    if (queue.size()>=128) return {};
    const auto id=QUuid::createUuid();
    const auto result=change([&]{
        auto encrypted=select(peer);
        if (!encrypted.ok()) return encrypted;
        QJsonObject content{{"v",1},{"type","read"},{"id",token(id)},{"from",label(local)},{"to",target},
                            {"body",QString::fromLatin1(original.toRfc4122().toBase64())}};
        if (group) content.insert("group",context);
        encrypted=engine.encrypt(QJsonDocument(content).toJson(QJsonDocument::Compact));
        if (encrypted.ok()) {
            QJsonObject row{{"to",target},{"read",message},{"cipher",QString::fromLatin1(encrypted.data.toBase64())}};
            if (group) {
                row.insert("group",context);
                row.insert("created",QDateTime::currentSecsSinceEpoch());
            }
            queue.insert(token(id),row);
        }
        return encrypted;
    });
    return result.ok() ? id : QUuid{};
}

bool Device::discardGroup(const QUuid &id) {
    const auto key=token(id);
    if (!queue.value(key).toObject().contains("group")) return true;
    return change([&] { queue.remove(key); return Result{Error::Ok,{}}; }).ok();
}

bool Device::retireRead(const QString &id) {
    if (!isRead(id)) return false;
    return change([&]{queue.remove(id); return Result{Error::Ok,{}};}).ok();
}

bool Device::discard(const QString &id,int progress,bool archive) {
    const auto row=queue.value(id).toObject();
    if (row.contains("group")) return false;
    const auto target=row.value("to").toString();
    const auto peer=CryptoEngine::Endpoint{QUuid(target.section('/',0,0)),quint8(target.section('/',1,1).toInt())};
    if (peer.account.isNull() || (archive && journal.size()>=8)) return false;
    return change([&] {
        queue.remove(id);
        if (!row.contains("read")) {
            if (progress==-1) {
                if (invalidated.size()>=128) invalidated.remove(invalidated.keys().first());
                invalidated.insert(id,target);
            }
            if (archive) recordProgress(peer,QUuid(id),progress);
        }
        return Result{Error::Ok,{}};
    }).ok();
}

Device::Result Device::seal(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &body,
                            bool archive,const QString &reply) {
    return seal(peer,id,body,archive,reply,nullptr);
}

Device::Result Device::sealGroup(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group &group,
                                 const QByteArray &body, const QString &reply) {
    return group.valid() ? seal(peer,id,body,false,reply,&group) : failed();
}

Device::Result Device::seal(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &body,
                            bool archive,const QString &reply,const Group *group) {
    if (id.isNull() || queue.contains(token(id)) || queue.size() >= 128 ||
        body.isEmpty() || body.size() > 8192 || (archive && journal.size()>=8) ||
        (!reply.isEmpty() && (QUuid(reply).isNull() || token(QUuid(reply))!=reply))) return failed();
    return change([&] {
        auto result = select(peer);
        if (!result.ok()) return result;
        QJsonObject content{{"v",1},{"type",body.startsWith(Attachment::marker) ? "attachment" : "chat"},
                            {"id",token(id)},{"from",label(local)},
                            {"to",label(peer)},{"body",QString::fromLatin1(body.toBase64())}};
        if (group) content.insert("group",group->encode());
        if (!reply.isEmpty()) content.insert("reply",reply);
        result = engine.encrypt(QJsonDocument(content).toJson(QJsonDocument::Compact));
        if (result.ok()) {
            QJsonObject row{{"to",label(peer)},{"cipher",QString::fromLatin1(result.data.toBase64())},
                            {"created",QDateTime::currentSecsSinceEpoch()}};
            if (group) row.insert("group",group->encode());
            queue.insert(token(id), row);
            if (archive) record(peer,id,true,body,reply);
        }
        return result;
    });
}

Device::Result Device::open(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &cipher,
                            Receipt *receipt,bool archive) {
    return open(peer,id,cipher,receipt,archive,nullptr);
}

Device::Result Device::openGroup(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group &group,
                                 const QByteArray &cipher, Receipt &receipt, bool confirmation,
                                 const std::function<bool(const QUuid &)> &original) {
    receipt = {};
    return group.valid() ? open(peer,id,cipher,&receipt,false,&group,confirmation,original) : failed();
}

Device::Result Device::open(const CryptoEngine::Endpoint &peer, const QUuid &id, const QByteArray &cipher,
                            Receipt *receipt,bool archive,const Group *group,bool expected,
                            const std::function<bool(const QUuid &)> &matches) {
    if (receipt) *receipt = {};
    if (id.isNull() || cipher.isEmpty() || cipher.size() > 49152 ||
        ((archive || group) && journal.size()>=8)) return failed();
    const QJsonValue context = group ? QJsonValue(group->encode()) : QJsonValue(QJsonValue::Undefined);
    const auto cache = label(peer) + "/" + token(id);
    const auto hash = QString::fromLatin1(QCryptographicHash::hash(cipher,QCryptographicHash::Sha256).toHex());
    if (active && receipt && receipts.contains(cache)) {
        const auto row = receipts.value(cache).toObject();
        if (row.value("hash") != hash || row.value("group") != context ||
            (group && row.value("confirmation").toBool()!=expected)) return failed();
        receipt->id = QUuid(row.value("id").toString());
        receipt->cipher = QByteArray::fromBase64(row.value("cipher").toString().toLatin1());
        receipt->read = row.value("read").toBool();
        receipt->delivered = row.value("confirmation").toBool() && !receipt->read;
        receipt->original = QUuid(row.value("original").toString());
        return failed(Error::Duplicate);
    }
    Receipt candidate;
    auto opened = change([&] {
        auto result = select(peer);
        if (!result.ok()) return result;
        const auto before = engine.save();
        if (!before.ok()) return before;
        result = engine.decrypt(cipher);
        if (!result.ok()) return result;
        const auto content = QJsonDocument::fromJson(result.data).object();
        const auto body = QByteArray::fromBase64Encoding(content.value("body").toString().toLatin1(),
                                                        QByteArray::AbortOnBase64DecodingErrors);
        const bool delivery = content.value("type")=="receipt";
        const bool read = content.value("type")=="read";
        const bool confirmation=delivery || read;
        const auto type=content.value("type");
        const bool attachment=body && body.decoded.startsWith(Attachment::marker);
        const bool quoted=content.contains("reply");
        const auto reply=content.value("reply").toString();
        if (content.size() != 6 + int(quoted) + int(group != nullptr) || content.value("group") != context ||
            (group && confirmation!=expected) ||
            (quoted && (confirmation || QUuid(reply).isNull() || token(QUuid(reply))!=reply)) ||
            content.value("v") != 1 || (!confirmation && type!=(attachment ? "attachment" : "chat")) ||
            content.value("id") != token(id) || content.value("from") != label(peer) ||
            content.value("to") != label(local) || !body || body.decoded.isEmpty() || body.decoded.size() > 8192) {
            if (!engine.restore(before.data).ok()) active = false;
            return failed();
        }
        if (confirmation) {
            const timing::Scope measure(timing::Step::Receipt);
            const auto original = QUuid::fromRfc4122(body.decoded);
            const auto row = queue.value(token(original)).toObject();
            const bool queued=row.value("group")==context && row.value("to")==label(peer) && !row.contains("read");
            if (!receipt || original.isNull() ||
                (group && !(queued || (matches && matches(original)))) ||
                (!group && (row.contains("group") ||
                            (delivery && !queued && invalidated.value(token(original))!=label(peer))))) {
                if (!engine.restore(before.data).ok()) active = false;
                return failed();
            }
            if (delivery || (group && read)) { queue.remove(token(original)); invalidated.remove(token(original)); }
            candidate.delivered=delivery;
            candidate.read=read;
            candidate.original = original;
            if (archive) recordProgress(peer,original,read ? 3 : 2);
            if (group) {
                if (order.size() >= 128) receipts.remove(order.takeFirst());
                order.append(cache);
                receipts.insert(cache,QJsonObject{{"hash",hash},{"group",context},{"confirmation",true},{"read",read},
                                                   {"original",token(original)}});
                journal.insert(cache+"/group",QJsonObject{{"group",context},{"peer",label(peer)},
                                                           {"id",token(original)},{"progress",read ? 3 : 2}});
            }
            return Result{Error::Ok, {}};
        }
        if (receipt) {
            const timing::Scope measure(timing::Step::Receipt);
            candidate.reply=reply;
            candidate.id = QUuid::createUuid();
            QJsonObject envelope{{"v",1},{"type","receipt"},{"id",token(candidate.id)},
                                 {"from",label(local)},{"to",label(peer)},
                                 {"body",QString::fromLatin1(id.toRfc4122().toBase64())}};
            if (group) envelope.insert("group",context);
            auto sealed = engine.encrypt(QJsonDocument(envelope).toJson(QJsonDocument::Compact));
            if (!sealed.ok()) {
                if (!engine.restore(before.data).ok()) active = false;
                return sealed;
            }
            candidate.cipher = sealed.data;
            if (order.size() >= 128) receipts.remove(order.takeFirst());
            order.append(cache);
            QJsonObject row{{"hash",hash},{"id",token(candidate.id)},
                            {"cipher",QString::fromLatin1(candidate.cipher.toBase64())}};
            if (group) row.insert("group",context);
            receipts.insert(cache,row);
        }
        if (archive) record(peer,id,false,body.decoded,reply);
        if (group) recordGroup(peer,id,*group,body.decoded,reply);
        return Result{Error::Ok, body.decoded};
    });
    if (opened.ok() && receipt) *receipt = candidate;
    return opened;
}

QByteArray Device::retry(const CryptoEngine::Endpoint &peer, const QUuid &id) const {
    return retry(peer,id,nullptr);
}
QByteArray Device::retryGroup(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group &group) const {
    return group.valid() ? retry(peer,id,&group) : QByteArray{};
}
QByteArray Device::retry(const CryptoEngine::Endpoint &peer, const QUuid &id, const Group *group) const {
    const auto item = queue.value(token(id)).toObject();
    if (!active || item.value("to") != label(peer)) return {};
    const QJsonValue context = group ? QJsonValue(group->encode()) : QJsonValue(QJsonValue::Undefined);
    if (item.value("group") != context) return {};
    return QByteArray::fromBase64(item.value("cipher").toString().toLatin1());
}

bool Device::session(const CryptoEngine::Endpoint &peer) {
    return select(peer).ok() && engine.session().data == QByteArray(1, char(1));
}
bool Device::verified(const CryptoEngine::Endpoint &peer) {
    const auto result = number(peer);
    return result.ok() && verifiedNumbers.value(label(peer)).toString().toLatin1() == result.data;
}
bool Device::verify(const CryptoEngine::Endpoint &peer, const QByteArray &expected) {
    const auto result = number(peer);
    if (!result.ok() || result.data != expected) return false;
    verifiedNumbers.insert(label(peer), QString::fromLatin1(expected));
    if (!persist()) active = false;
    return active;
}

QString Device::check(const CryptoEngine::Endpoint &peer,const QByteArray &key) const {
    const auto entry = bindings.value(token(peer.account)).toObject();
    if (entry.isEmpty()) return "new";
    return entry.value("device") == peer.device && entry.value("key").toString().toLatin1() == key.toBase64()
        ? "known" : "changed";
}
