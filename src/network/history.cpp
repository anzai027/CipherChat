#include "history.h"
#include "attachment.h"
#include "timing.h"
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QSqlError>
#include <QScopeGuard>
#include <sodium.h>
#include <limits>

namespace {
constexpr auto nonceSize=crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
constexpr auto tagSize=crypto_aead_xchacha20poly1305_ietf_ABYTES;
constexpr auto keySize=crypto_aead_xchacha20poly1305_ietf_KEYBYTES;

qint64 window(const QList<qint64> &order,qint64 before) {
    // 同一页内尽量带上命中之后的 24 条消息，不能用全局序号做减法。
    if (order.size()>25) return order.at(order.size()-26);
    return before>0 ? before : std::numeric_limits<qint64>::max();
}

const unsigned char *read(const QByteArray &bytes) {
    return reinterpret_cast<const unsigned char *>(bytes.constData());
}
unsigned char *write(QByteArray &bytes) {
    return reinterpret_cast<unsigned char *>(bytes.data());
}
bool uuid(const QString &value) {
    const QUuid id(value);
    return !id.isNull() && id.toString(QUuid::WithoutBraces)==value;
}
}

History::History(const QString &path,const QUuid &owner)
    : owner(owner), vault(path+".key"), db(QSqlDatabase::addDatabase("QSQLITE",QUuid::createUuid().toString())) {
    if (owner.isNull() || sodium_init()<0) return;
    const bool exists=QFileInfo::exists(path);
    auto state=vault.load(key);
    if (state==Vault::Status::Missing && !exists) {
        key.resize(keySize);
        randombytes_buf(key.data(),key.size());
        state=vault.save(key);
    }
    if (state!=Vault::Status::Ok || key.size()!=keySize) return;
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1000");
    if (!db.open()) return;
    QSqlQuery query(db);
    if (!query.exec("PRAGMA synchronous=FULL") || !query.exec("PRAGMA secure_delete=ON") ||
        !query.exec("CREATE TABLE IF NOT EXISTS marker(id INTEGER PRIMARY KEY CHECK(id=1), value BLOB NOT NULL)") ||
        !query.exec(R"sql(CREATE TABLE IF NOT EXISTS history(
            seq INTEGER PRIMARY KEY, peer TEXT NOT NULL, message TEXT NOT NULL, mine INTEGER NOT NULL,
            time INTEGER NOT NULL, seen INTEGER NOT NULL DEFAULT 0, progress INTEGER NOT NULL DEFAULT 0,
            cipher BLOB NOT NULL, UNIQUE(peer,message,mine)
        ))sql") || !query.exec("CREATE INDEX IF NOT EXISTS history_peer ON history(peer,seq)") ||
        !query.exec("CREATE TABLE IF NOT EXISTS settings(peer TEXT PRIMARY KEY, pinned INTEGER, muted INTEGER)") ||
        !query.exec("CREATE TABLE IF NOT EXISTS contacts(id INTEGER PRIMARY KEY CHECK(id=1), cipher BLOB NOT NULL)") ||
        !query.exec("SELECT value FROM marker WHERE id=1")) return;
    const auto context=QByteArray("cipherchat/history/1/")+owner.toRfc4122();
    if (query.next()) {
        const bool valid=decrypt(query.value(0).toByteArray(),context)=="history-key-check";
        query.finish();
        active=valid && prepareGroups();
        return;
    }
    if (exists) return;
    query.prepare("INSERT INTO marker(id,value) VALUES(1,?)");
    query.addBindValue(encrypt("history-key-check",context));
    active=query.exec() && prepareGroups();
}

bool History::prepareGroups() {
    if (!db.transaction()) return false;
    auto rollback=qScopeGuard([this] { db.rollback(); });
    QSqlQuery query(db);
    if (!query.exec(R"sql(CREATE TABLE IF NOT EXISTS room_history(
            seq INTEGER PRIMARY KEY, room TEXT NOT NULL, message TEXT NOT NULL, sender TEXT NOT NULL,
            delivery TEXT NOT NULL, time INTEGER NOT NULL, seen INTEGER NOT NULL, cipher BLOB NOT NULL,
            hidden INTEGER NOT NULL DEFAULT 0,
            UNIQUE(room,message,sender)
        ))sql") ||
        !query.exec("CREATE INDEX IF NOT EXISTS room_history_page ON room_history(room,seq)") ||
        !query.exec(R"sql(CREATE TABLE IF NOT EXISTS room_delivery(
            id TEXT PRIMARY KEY, seq INTEGER NOT NULL, peer TEXT NOT NULL,
            state INTEGER NOT NULL DEFAULT 0, UNIQUE(seq,peer)
        ))sql") ||
        !query.exec("CREATE INDEX IF NOT EXISTS room_delivery_pending ON room_delivery(state,seq)") ||
        !query.exec("CREATE TABLE IF NOT EXISTS room_settings(room TEXT PRIMARY KEY,pinned INTEGER,muted INTEGER)") ||
        !query.exec("PRAGMA table_info(room_history)")) return false;
    bool hidden=false;
    while (query.next()) if (query.value(1)=="hidden") hidden=true;
    query.finish();
    if (!hidden && !query.exec("ALTER TABLE room_history ADD COLUMN hidden INTEGER NOT NULL DEFAULT 0")) return false;
    query.finish();
    if (!db.commit()) return false;
    rollback.dismiss();
    return true;
}

History::~History() {
    if (!key.isEmpty()) sodium_memzero(key.data(),key.size());
    const auto name=db.connectionName();
    db.close();
    db={};
    QSqlDatabase::removeDatabase(name);
}

QByteArray History::aad(const QString &peer,const QString &id,bool mine) const {
    return QJsonDocument(QJsonArray{"cipherchat/history/row/1",owner.toString(),peer,id,mine}).toJson(QJsonDocument::Compact);
}

QByteArray History::encrypt(const QByteArray &body,const QByteArray &context) const {
    QByteArray packet(nonceSize+body.size()+tagSize,Qt::Uninitialized);
    auto *out=write(packet);
    randombytes_buf(out,nonceSize);
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(out+nonceSize,nullptr,read(body),body.size(),
            read(context),context.size(),nullptr,out,read(key))!=0) return {};
    return packet;
}
QByteArray History::decrypt(const QByteArray &cipher,const QByteArray &context) const {
    if (cipher.size()<=nonceSize+tagSize || cipher.size()>65536) return {};
    QByteArray plain(cipher.size()-nonceSize-tagSize,Qt::Uninitialized);
    if (crypto_aead_xchacha20poly1305_ietf_decrypt(write(plain),nullptr,nullptr,read(cipher)+nonceSize,
            cipher.size()-nonceSize,read(context),context.size(),read(cipher),read(key))!=0) return {};
    return plain;
}

bool History::put(const QString &peer,const QString &id,bool mine,const QString &text,const QString &reply) {
    if (!active || !uuid(peer) || !uuid(id) || (!reply.isEmpty() && !uuid(reply)) ||
        text.isEmpty() || text.toUtf8().size()>8192) return false;
    const auto body=QJsonDocument(QJsonObject{{"body",text},{"reply",reply}}).toJson(QJsonDocument::Compact);
    const auto cipher=encrypt(body,aad(peer,id,mine));
    const timing::Scope measure(timing::Step::History);
    QSqlQuery query(db);
    query.prepare("INSERT INTO history(peer,message,mine,time,seen,cipher) VALUES(?,?,?,?,?,?) "
                  "ON CONFLICT(peer,message,mine) DO NOTHING");
    for (const auto &value : QList<QVariant>{peer,id,mine,QDateTime::currentMSecsSinceEpoch(),mine,cipher})
        query.addBindValue(value);
    return !cipher.isEmpty() && query.exec();
}

QVariantMap History::page(const QString &peer,qint64 before,const QString &search) {
    if (!active || !uuid(peer) || search.size()>256) return {{"error",true}};
    QSqlQuery query(db);
    query.prepare("SELECT seq,message,mine,time,progress,cipher FROM history WHERE peer=? AND seq<? ORDER BY seq DESC LIMIT ?");
    query.addBindValue(peer);
    query.addBindValue(before>0 ? before : std::numeric_limits<qint64>::max());
    const int limit=search.isEmpty() ? 60 : 128;
    query.addBindValue(limit);
    if (!query.exec()) return {{"error",true}};
    QList<qint64> order;
    int scanned=0;
    qint64 cursor=0;
    QVariantList rows;
    while (query.next()) {
        ++scanned;
        cursor=query.value(0).toLongLong();
        const auto id=query.value(1).toString();
        const bool mine=query.value(2).toBool();
        const auto body=QJsonDocument::fromJson(decrypt(query.value(5).toByteArray(),aad(peer,id,mine))).object();
        const auto text=body.value("body").toString();
        if (text.isEmpty()) return {{"error",true}};
        if (!search.isEmpty()) {
            order.append(cursor);
            Attachment::Description file;
            const auto match=Attachment::encoded(text) ?
                Attachment::inspect(text,file) && file.name.contains(search,Qt::CaseInsensitive) :
                text.contains(search,Qt::CaseInsensitive);
            if (!match) continue;
        }
        QVariantMap row{{"account",peer},{"id",id},{"mine",mine},{"body",text},
                 {"reply",body.value("reply").toString()},{"progress",query.value(4)},
                 {"stamp",query.value(3)},{"time",QDateTime::fromMSecsSinceEpoch(query.value(3).toLongLong()).toString("MM-dd HH:mm")}};
        if (!search.isEmpty()) row["before"]=window(order,before);
        rows.prepend(row);
    }
    return {{"rows",rows},{"next",scanned==limit ? cursor : 0}};
}

QVariantMap History::reference(const QString &peer,const QString &id,bool group) {
    if (!active || !uuid(peer) || !uuid(id)) return {};
    QSqlQuery find(db);
    find.prepare(group ? "SELECT seq,sender,hidden FROM room_history WHERE room=? AND message=? LIMIT 2"
                       : "SELECT seq,mine FROM history WHERE peer=? AND message=? LIMIT 2");
    find.addBindValue(peer);
    find.addBindValue(id);
    if (!find.exec() || !find.next() || (group && find.value(2).toInt()!=0)) return {};
    const auto seq=find.value(0).toLongLong();
    const auto self=owner.toString(QUuid::WithoutBraces);
    const auto author=group ? find.value(1).toString() : (find.value(1).toBool() ? self : peer);
    // 同号引用没有发送者信息，不能靠顺序猜测。
    if (seq<=0 || !uuid(author) || find.next() || find.lastError().isValid()) return {};
    QSqlQuery around(db);
    around.prepare(group ? "SELECT seq FROM room_history WHERE room=? AND hidden=0 AND seq>? ORDER BY seq LIMIT 1 OFFSET 24"
                         : "SELECT seq FROM history WHERE peer=? AND seq>? ORDER BY seq LIMIT 1 OFFSET 24");
    around.addBindValue(peer);
    around.addBindValue(seq);
    if (!around.exec()) return {};
    const auto before=around.next() ? around.value(0).toLongLong() : std::numeric_limits<qint64>::max();
    if (around.lastError().isValid() || before<=seq) return {};
    return {{"author",author},{"mine",author==self},{"id",id},{"before",before},{"reference",true}};
}

bool History::erase(const QString &peer,const QString &id,const QString &author,bool group) {
    if (!active || !uuid(peer) || !uuid(id) || !uuid(author)) return false;
    const bool own=author==owner.toString(QUuid::WithoutBraces);
    QSqlQuery query(db);
    if (!group) {
        if (!own && author!=peer) return false;
        query.prepare("DELETE FROM history WHERE peer=? AND message=? AND mine=? "
                      "AND (mine=0 OR progress NOT IN (0,1))");
        query.addBindValue(peer);
        query.addBindValue(id);
        query.addBindValue(own);
        return query.exec() && query.numRowsAffected()==1;
    }
    if (!db.transaction()) return false;
    // 保留去重键，只有终态群发才能清理本机正文。
    query.prepare("UPDATE room_history SET hidden=1,seen=1,cipher=CASE WHEN ? THEN cipher ELSE X'' END "
                  "WHERE room=? AND message=? AND sender=? AND hidden=0 "
                  "AND NOT EXISTS(SELECT 1 FROM room_delivery d WHERE d.seq=room_history.seq AND d.state IN (0,1))");
    query.addBindValue(own);
    query.addBindValue(peer);
    query.addBindValue(id);
    query.addBindValue(author);
    const bool ok=query.exec() && query.numRowsAffected()==1;
    query.finish();
    if (ok && (!own || groupScrub(peer,id)) && db.commit()) return true;
    db.rollback();
    return false;
}

bool History::clear(const QString &peer) {
    QSqlQuery query(db);
    query.prepare("DELETE FROM history WHERE peer=?");
    query.addBindValue(peer);
    return active && uuid(peer) && query.exec();
}
bool History::seen(const QString &peer) {
    QSqlQuery query(db);
    query.prepare("UPDATE history SET seen=1 WHERE peer=? AND mine=0 AND seen=0");
    query.addBindValue(peer);
    return active && uuid(peer) && query.exec();
}
QStringList History::unseen(const QString &peer) {
    if (!active || !uuid(peer)) return {};
    QSqlQuery query(db);
    query.prepare("SELECT message FROM history WHERE peer=? AND mine=0 AND seen=0 ORDER BY seq DESC LIMIT 60");
    query.addBindValue(peer);
    QStringList ids;
    if (query.exec()) while (query.next()) ids.prepend(query.value(0).toString());
    return ids;
}
bool History::seen(const QString &peer,const QString &id) {
    QSqlQuery query(db);
    query.prepare("UPDATE history SET seen=1 WHERE peer=? AND message=? AND mine=0");
    query.addBindValue(peer); query.addBindValue(id);
    return active && uuid(peer) && uuid(id) && query.exec();
}
bool History::status(const QString &peer,const QString &id,int progress) {
    const timing::Scope measure(timing::Step::HistoryStatus);
    QSqlQuery query(db);
    query.prepare("UPDATE history SET progress=CASE WHEN ?>=2 THEN MAX(progress,?) "
                  "WHEN progress>=2 OR progress<0 THEN progress ELSE ? END WHERE peer=? AND message=? AND mine=1");
    for (const auto &value : QList<QVariant>{progress,progress,progress,peer,id}) query.addBindValue(value);
    return active && uuid(peer) && uuid(id) && query.exec();
}
bool History::settings(const QString &peer,bool pinned,bool muted) {
    QSqlQuery query(db);
    query.prepare("INSERT INTO settings(peer,pinned,muted) VALUES(?,?,?) "
                  "ON CONFLICT(peer) DO UPDATE SET pinned=excluded.pinned,muted=excluded.muted");
    query.addBindValue(peer); query.addBindValue(pinned); query.addBindValue(muted);
    return active && uuid(peer) && query.exec();
}
QVariantMap History::summary() {
    QVariantMap rows;
    if (!active) return rows;
    QSqlQuery query(db);
    if (query.exec(R"sql(SELECT h.peer,MAX(h.time),SUM(CASE WHEN h.seen=0 THEN 1 ELSE 0 END),
                       COALESCE(s.pinned,0),COALESCE(s.muted,0) FROM history h
                       LEFT JOIN settings s ON s.peer=h.peer GROUP BY h.peer
                       UNION ALL SELECT peer,0,0,pinned,muted FROM settings s
                       WHERE NOT EXISTS (SELECT 1 FROM history h WHERE h.peer=s.peer)
                       ORDER BY 4 DESC,2 DESC LIMIT 256)sql")) {
        while (query.next())
            rows.insert(query.value(0).toString(),QVariantMap{{"last",query.value(1)},{"unread",query.value(2)},
                        {"pinned",query.value(3).toBool()},{"muted",query.value(4).toBool()}});
    }
    previews(rows,false);
    return rows;
}

bool History::cache(const QJsonArray &contacts) {
    if (!active || contacts.size()>64) return false;
    QJsonArray rows;
    for (const auto &item : contacts) {
        const auto row=item.toObject();
        rows.append(QJsonObject{{"account",row.value("account")},{"name",row.value("name")},
                                {"avatar",row.value("avatar")},{"username",row.value("username")}});
    }
    const auto bytes=QJsonDocument(rows).toJson(QJsonDocument::Compact);
    if (rows==this->contacts()) return true;
    if (bytes.size()>32768) return false;
    const auto cipher=encrypt(bytes,QByteArray("cipherchat/history/contacts/1/")+owner.toRfc4122());
    QSqlQuery query(db);
    query.prepare("INSERT INTO contacts(id,cipher) VALUES(1,?) ON CONFLICT(id) DO UPDATE SET cipher=excluded.cipher");
    query.addBindValue(cipher);
    return !cipher.isEmpty() && query.exec();
}
QJsonArray History::contacts() {
    QSqlQuery query(db);
    if (!active || !query.exec("SELECT cipher FROM contacts WHERE id=1") || !query.next()) return {};
    return QJsonDocument::fromJson(decrypt(query.value(0).toByteArray(),
            QByteArray("cipherchat/history/contacts/1/")+owner.toRfc4122())).array();
}

namespace {
QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
QByteArray roomContext(const QUuid &owner,const QString &room,const QString &message,const QString &sender,
                       const QString &delivery) {
    return QJsonDocument(QJsonArray{"cipherchat/history/group/1",token(owner),room,message,sender,delivery})
        .toJson(QJsonDocument::Compact);
}
}

void History::previews(QVariantMap &rows,bool group) {
    QSqlQuery query(db);
    if (!query.prepare(group ?
        "SELECT message,sender,delivery,cipher,(SELECT MIN(state) FROM room_delivery d WHERE d.seq=h.seq) "
        "FROM room_history h WHERE room=? AND hidden=0 AND time=? ORDER BY seq DESC LIMIT 1" :
        "SELECT message,mine,NULL,cipher,progress FROM history WHERE peer=? AND time=? ORDER BY seq DESC LIMIT 1")) return;
    for (auto it=rows.begin();it!=rows.end();++it) {
        auto row=it.value().toMap();
        if (!row.value("last").toLongLong()) continue;
        query.bindValue(0,it.key());
        query.bindValue(1,row.value("last"));
        if (!query.exec() || !query.next()) continue;
        const auto id=query.value(0).toString();
        const auto sender=group ? query.value(1).toString() : query.value(1).toBool() ? token(owner) : it.key();
        const auto context=group ? roomContext(owner,it.key(),id,sender,query.value(2).toString()) :
                                  aad(it.key(),id,query.value(1).toBool());
        const auto body=QJsonDocument::fromJson(decrypt(query.value(3).toByteArray(),context)).object();
        auto text=body.value("body").toString();
        if (text.isEmpty()) continue;
        if (Attachment::encoded(text)) {
            Attachment::Description file;
            if (!Attachment::inspect(text,file)) continue;
            const bool photo=file.media.startsWith("image/");
            row["kind"]=photo ? "photo" : "file";
            row["filename"]=file.name.simplified().left(100);
            text=(photo ? QStringLiteral("[图片] ") : QStringLiteral("[文件] "))+file.name;
        }
        if (!body.value("reply").toString().isEmpty()) text.prepend("↳ ");
        row["preview"]=text.simplified().left(100);
        row["author"]=sender;
        if (sender==token(owner)) {
            row["message"]=id;
            row["progress"]=query.value(4);
        }
        it.value()=row;
    }
}

History::Draft History::groupCreate(const Device::Group &group,const QString &text,const QString &reply,const QJsonArray &targets) {
    if (!active || !group.valid() || text.isEmpty() || text.toUtf8().size()>8192 ||
        (!reply.isEmpty() && !uuid(reply)) || targets.isEmpty() || targets.size()>=GroupState::limit) return Draft::Failed;
    const auto room=token(group.room), message=token(group.message), sender=token(owner);
    const auto body=QJsonDocument(QJsonObject{{"body",text},{"reply",reply},{"group",group.encode()},{"targets",targets}})
        .toJson(QJsonDocument::Compact);
    const auto cipher=encrypt(body,roomContext(owner,room,message,sender,message));
    if (cipher.isEmpty() || !db.transaction()) return Draft::Failed;
    QSqlQuery query(db);
    auto fail=[&](Draft issue=Draft::Failed) {
        query.finish();
        return db.rollback() ? issue : Draft::Failed;
    };
    if (!query.exec("SELECT COUNT(*) FROM room_delivery WHERE state IN (0,1)") || !query.next()) return fail();
    if (query.value(0).toInt()+targets.size()>128) return fail(Draft::Full);
    query.finish();
    query.prepare("INSERT INTO room_history(room,message,sender,delivery,time,seen,cipher) VALUES(?,?,?,?,?,1,?)");
    for (const auto &value : QList<QVariant>{room,message,sender,message,QDateTime::currentMSecsSinceEpoch(),cipher})
        query.addBindValue(value);
    if (!query.exec()) return fail();
    const auto seq=query.lastInsertId();
    query.prepare("INSERT INTO room_delivery(id,seq,peer) VALUES(?,?,?)");
    for (const auto &value : targets) {
        const auto row=value.toArray();
        const auto id=row.at(0).toString();
        const auto member=GroupMember::decode(row.at(1).toArray());
        if (row.size()!=2 || !uuid(id) || !member || member->account==owner) return fail();
        query.bindValue(0,id); query.bindValue(1,seq); query.bindValue(2,token(member->account));
        if (!query.exec()) return fail();
    }
    query.finish();
    return db.commit() ? Draft::Saved : fail();
}

bool History::groupPut(const Device::Group &group,const QString &sender,const QString &id,const QString &text,
                       const QString &reply) {
    if (!active || !group.valid() || !uuid(sender) || sender==token(owner) || !uuid(id) ||
        text.isEmpty() || text.toUtf8().size()>8192 || (!reply.isEmpty() && !uuid(reply))) return false;
    const auto room=token(group.room), message=token(group.message);
    const auto body=QJsonDocument(QJsonObject{{"body",text},{"reply",reply},{"group",group.encode()}})
        .toJson(QJsonDocument::Compact);
    const auto cipher=encrypt(body,roomContext(owner,room,message,sender,id));
    QSqlQuery query(db);
    query.prepare("INSERT INTO room_history(room,message,sender,delivery,time,seen,cipher) VALUES(?,?,?,?,?,0,?) "
                  "ON CONFLICT(room,message,sender) DO NOTHING");
    for (const auto &value : QList<QVariant>{room,message,sender,id,QDateTime::currentMSecsSinceEpoch(),cipher})
        query.addBindValue(value);
    return !cipher.isEmpty() && query.exec();
}

bool History::groupProgress(const Device::Group &group,const QString &id,const QString &peer,int state) {
    if (!active || !group.valid() || !uuid(id) || !uuid(peer) || state<-4 || state>3) return false;
    const bool terminal=state<0 || state>=2;
    if (terminal && !db.transaction()) return false;
    auto rollback=qScopeGuard([&] { if (terminal) db.rollback(); });
    QSqlQuery query(db);
    query.prepare(R"sql(UPDATE room_delivery SET state=CASE WHEN ?>=2 THEN MAX(state,?)
                  WHEN state>=2 OR state<0 THEN state ELSE ? END WHERE id=? AND peer=? AND seq IN
                  (SELECT seq FROM room_history WHERE room=? AND message=? AND sender=?))sql");
    for (const auto &value : QList<QVariant>{state,state,state,id,peer,token(group.room),token(group.message),token(owner)})
        query.addBindValue(value);
    if (!query.exec() || query.numRowsAffected()!=1) return false;
    query.finish();
    if (terminal && (!groupScrub(token(group.room),token(group.message)) || !db.commit())) return false;
    rollback.dismiss();
    return true;
}

QJsonArray History::groupPending() {
    QJsonArray rows;
    QSqlQuery query(db);
    if (!active || !query.exec(R"sql(SELECT d.id,d.peer,d.state,h.room,h.message,h.sender,h.cipher,h.time
        FROM room_delivery d JOIN room_history h ON h.seq=d.seq WHERE d.state IN (0,1) ORDER BY h.seq,d.id LIMIT 128)sql"))
        return rows;
    while (query.next()) {
        const auto id=query.value(0).toString(), peer=query.value(1).toString(), room=query.value(3).toString(),
            message=query.value(4).toString(), sender=query.value(5).toString();
        const auto body=QJsonDocument::fromJson(decrypt(query.value(6).toByteArray(),
                                                roomContext(owner,room,message,sender,message))).object();
        for (const auto &value : body.value("targets").toArray()) {
            const auto row=value.toArray();
            const auto member=GroupMember::decode(row.at(1).toArray());
            if (row.at(0)==id && member && token(member->account)==peer)
                rows.append(QJsonObject{{"id",id},{"target",row.at(1)},{"state",query.value(2).toInt()},
                    {"group",body.value("group")},{"body",body.value("body")},{"reply",body.value("reply")},
                    {"time",query.value(7).toLongLong()}});
        }
    }
    return rows;
}

QVariantMap History::groupPage(const QString &room,qint64 before,const QString &search,const QString &sent) {
    if (!active || !uuid(room) || search.size()>256 || (!sent.isEmpty() && !uuid(sent))) return {{"error",true}};
    QSqlQuery query(db);
    // 翻阅旧记录时，回执只需刷新本人的这一条。
    QString sql="SELECT seq,message,sender,delivery,time,cipher FROM room_history WHERE room=? AND hidden=0 ";
    if (!sent.isEmpty()) sql+="AND sender=? AND message=? ";
    query.prepare(sql+"AND seq<? ORDER BY seq DESC LIMIT ?");
    query.addBindValue(room);
    if (!sent.isEmpty()) {
        query.addBindValue(token(owner));
        query.addBindValue(sent);
    }
    query.addBindValue(before>0 ? before : std::numeric_limits<qint64>::max());
    const int limit=search.isEmpty() ? 60 : 128;
    query.addBindValue(limit);
    if (!query.exec()) return {{"error",true}};
    QVariantList rows;
    QList<qint64> order;
    int scanned=0;
    qint64 cursor=0;
    while (query.next()) {
        ++scanned;
        cursor=query.value(0).toLongLong();
        const auto message=query.value(1).toString(), sender=query.value(2).toString();
        const auto body=QJsonDocument::fromJson(decrypt(query.value(5).toByteArray(),
            roomContext(owner,room,message,sender,query.value(3).toString()))).object();
        const auto text=body.value("body").toString();
        if (text.isEmpty()) return {{"error",true}};
        if (!search.isEmpty()) {
            order.append(cursor);
            Attachment::Description file;
            const auto match=Attachment::encoded(text) ?
                Attachment::inspect(text,file) && file.name.contains(search,Qt::CaseInsensitive) :
                text.contains(search,Qt::CaseInsensitive);
            if (!match) continue;
        }
        QVariantList states;
        if (sender==token(owner)) {
            QSqlQuery details(db);
            details.prepare("SELECT id,peer,state FROM room_delivery WHERE seq=? ORDER BY peer");
            details.addBindValue(cursor);
            if (!details.exec()) return {{"error",true}};
            while (details.next()) states.append(QVariantMap{{"id",details.value(0)},{"account",details.value(1)},
                                                             {"progress",details.value(2)}});
        }
        QVariantMap row{{"account",room},{"id",message},{"sender",sender},{"mine",sender==token(owner)},
             {"body",text},{"reply",body.value("reply").toString()},{"targets",states},
             {"stamp",query.value(4)},{"time",QDateTime::fromMSecsSinceEpoch(query.value(4).toLongLong()).toString("MM-dd HH:mm")}};
        if (!search.isEmpty()) row["before"]=window(order,before);
        rows.prepend(row);
    }
    return {{"rows",rows},{"next",scanned==limit ? cursor : 0}};
}

bool History::groupOriginal(const Device::Group &group,const QString &id,const GroupMember &member) {
    if (!active || !group.valid() || !uuid(id) || !member.valid()) return false;
    const auto room=token(group.room), message=token(group.message), sender=token(owner);
    QSqlQuery query(db);
    query.prepare(R"sql(SELECT h.cipher FROM room_history h JOIN room_delivery d ON d.seq=h.seq
        WHERE h.room=? AND h.message=? AND h.sender=? AND d.peer=? AND d.id=?)sql");
    for (const auto &value : {room,message,sender,token(member.account),id}) query.addBindValue(value);
    if (!query.exec() || !query.next()) return false;
    const auto body=QJsonDocument::fromJson(decrypt(query.value(0).toByteArray(),
                                        roomContext(owner,room,message,sender,message))).object();
    return body.value("group")==group.encode() &&
           body.value("targets").toArray().contains(QJsonArray{id,member.encode()});
}

QString History::attachment(const QString &room,const QString &id,bool group) {
    if (!active || !uuid(room) || !uuid(id)) return {};
    QSqlQuery query(db);
    if (!query.prepare(group ? "SELECT cipher,sender,delivery FROM room_history WHERE room=? AND message=? AND hidden=0"
                             : "SELECT cipher,mine FROM history WHERE peer=? AND message=?")) return {};
    query.addBindValue(room);
    query.addBindValue(id);
    if (!query.exec() || !query.next()) return {};
    const auto context=group ? roomContext(owner,room,id,query.value(1).toString(),query.value(2).toString()) :
                               aad(room,id,query.value(1).toBool());
    const auto body=QJsonDocument::fromJson(decrypt(query.value(0).toByteArray(),context)).object().value("body").toString();
    return !query.next() && !query.lastError().isValid() && Attachment::encoded(body) ? body : QString{};
}

QJsonArray History::groupUnread(const QString &room) {
    if (!active || !uuid(room)) return {};
    QSqlQuery query(db);
    query.prepare("SELECT message,sender,delivery,cipher FROM room_history WHERE room=? AND seen=0 "
                  "AND hidden=0 ORDER BY seq LIMIT 60");
    query.addBindValue(room);
    QJsonArray rows;
    if (query.exec()) while (query.next()) {
        const auto message=query.value(0).toString(), sender=query.value(1).toString(), id=query.value(2).toString();
        const auto body=QJsonDocument::fromJson(decrypt(query.value(3).toByteArray(),
                                                       roomContext(owner,room,message,sender,id))).object();
        rows.append(QJsonObject{{"sender",sender},{"id",id},{"group",body.value("group")}});
    }
    return rows;
}

bool History::groupSeen(const QString &room,const QString &sender,const QString &delivery) {
    if (!active || !uuid(room) || !uuid(sender) || !uuid(delivery)) return false;
    QSqlQuery query(db);
    query.prepare("UPDATE room_history SET seen=1 WHERE room=? AND sender=? AND delivery=?");
    for (const auto &value : {room,sender,delivery}) query.addBindValue(value);
    return query.exec() && query.numRowsAffected()==1;
}

bool History::groupSettings(const QString &room,bool pinned,bool muted) {
    QSqlQuery query(db);
    query.prepare("INSERT INTO room_settings(room,pinned,muted) VALUES(?,?,?) "
                  "ON CONFLICT(room) DO UPDATE SET pinned=excluded.pinned,muted=excluded.muted");
    query.addBindValue(room); query.addBindValue(pinned); query.addBindValue(muted);
    return active && uuid(room) && query.exec();
}

QVariantMap History::groupSummary() {
    if (!active) return {};
    QSqlQuery query(db);
    QVariantMap rows;
    if (query.exec(R"sql(SELECT h.room,MAX(h.time),SUM(1-h.seen),COALESCE(s.pinned,0),COALESCE(s.muted,0)
                         FROM room_history h LEFT JOIN room_settings s ON s.room=h.room WHERE h.hidden=0
                         GROUP BY h.room UNION ALL SELECT room,0,0,pinned,muted FROM room_settings s
                         WHERE NOT EXISTS(SELECT 1 FROM room_history h WHERE h.room=s.room AND h.hidden=0)
                         ORDER BY 4 DESC,2 DESC LIMIT 128)sql")) {
        while (query.next()) rows.insert(query.value(0).toString(),QVariantMap{{"last",query.value(1)},
            {"unread",query.value(2)},{"pinned",query.value(3)},{"muted",query.value(4)}});
    }
    previews(rows,true);
    return rows;
}

bool History::groupClear(const QString &room) {
    if (!active || !uuid(room) || !db.transaction()) return false;
    QSqlQuery query(db);
    query.prepare("UPDATE room_history SET hidden=1,seen=1,cipher=X'' WHERE room=? AND sender<>?");
    query.addBindValue(room); query.addBindValue(token(owner));
    bool ok=query.exec();
    query.finish();
    query.prepare("UPDATE room_history SET hidden=1 WHERE room=? AND sender=? AND hidden=0");
    query.addBindValue(room); query.addBindValue(token(owner));
    ok=ok && query.exec();
    query.finish();
    if (ok && groupScrub(room) && db.commit()) return true;
    db.rollback();
    return false;
}

bool History::groupScrub(const QString &room,const QString &message) {
    const auto sender=token(owner);
    QSqlQuery find(db), update(db);
    find.prepare(R"sql(SELECT seq,message,cipher FROM room_history h
        WHERE h.room=? AND h.sender=? AND h.hidden=1 AND (COALESCE(?,'')='' OR h.message=?)
        AND NOT EXISTS(SELECT 1 FROM room_delivery d WHERE d.seq=h.seq AND d.state IN (0,1)))sql");
    for (const auto &value : {room,sender,message,message}) find.addBindValue(value);
    update.prepare("UPDATE room_history SET cipher=?,hidden=2 WHERE seq=?");
    if (!find.exec()) return false;
    while (find.next()) {
        const auto id=find.value(1).toString();
        const auto context=roomContext(owner,room,id,sender,id);
        auto body=QJsonDocument::fromJson(decrypt(find.value(2).toByteArray(),context)).object();
        body.remove("body");
        body.remove("reply");
        const auto cipher=encrypt(QJsonDocument(body).toJson(QJsonDocument::Compact),context);
        if (cipher.isEmpty()) return false;
        update.bindValue(0,cipher); update.bindValue(1,find.value(0));
        if (!update.exec()) return false;
    }
    return !find.lastError().isValid();
}
