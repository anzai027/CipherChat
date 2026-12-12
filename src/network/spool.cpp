#include "spool.h"
#include "timing.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

Spool::Spool(const QString &path)
    : db(QSqlDatabase::addDatabase("QSQLITE",QUuid::createUuid().toString())) {
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1000");
    if (!db.open()) return;
    QSqlQuery query(db);
    active=query.exec("PRAGMA synchronous=FULL") && query.exec(R"sql(
        CREATE TABLE IF NOT EXISTS envelopes(
            sender BLOB NOT NULL, message BLOB NOT NULL, recipient BLOB NOT NULL,
            digest BLOB NOT NULL, cipher BLOB, expiry INTEGER NOT NULL, terminal INTEGER NOT NULL DEFAULT 0,
            UNIQUE(sender,message)
        ))sql") &&
        query.exec("CREATE INDEX IF NOT EXISTS inbox ON envelopes(recipient) WHERE cipher IS NOT NULL") &&
        query.exec("CREATE INDEX IF NOT EXISTS outbox ON envelopes(sender) WHERE cipher IS NOT NULL") &&
        query.exec("CREATE INDEX IF NOT EXISTS expiry ON envelopes(expiry)");
    if (!active || !query.exec("PRAGMA table_info(envelopes)")) { active=false; return; }
    bool terminal=false, route=false;
    while (query.next()) {
        terminal |= query.value(1)=="terminal";
        route |= query.value(1)=="route";
    }
    query.finish();
    if (!terminal) active=query.exec("ALTER TABLE envelopes ADD COLUMN terminal INTEGER NOT NULL DEFAULT 0");
    if (active && !route) active=query.exec("ALTER TABLE envelopes ADD COLUMN route BLOB NOT NULL DEFAULT X''");
}

Spool::~Spool() {
    const auto name=db.connectionName();
    db.close();
    db={};
    QSqlDatabase::removeDatabase(name);
}

bool Spool::expire(qint64 now) {
    if (!active || !db.transaction()) return false;
    if (sweep(now) && db.commit()) return true;
    db.rollback();
    return false;
}

bool Spool::sweep(qint64 now) {
    QSqlQuery mark(db);
    mark.prepare("UPDATE envelopes SET cipher=NULL,terminal=1,expiry=? WHERE expiry<=? AND cipher IS NOT NULL");
    mark.addBindValue(now+lifetime);
    mark.addBindValue(now);
    if (!mark.exec()) return false;
    QSqlQuery query(db);
    query.prepare("DELETE FROM envelopes WHERE expiry<=?");
    query.addBindValue(now);
    return query.exec();
}

QString Spool::save(const QUuid &from,const QUuid &to,const QUuid &id,const QByteArray &cipher,qint64 now) {
    return saveGroup(from,to,id,cipher,now,{}, {});
}

QString Spool::saveGroup(const QUuid &from,const QUuid &to,const QUuid &id,const QByteArray &cipher,qint64 now,
                         const QJsonObject &route,const std::function<QString(const QSqlDatabase &)> &authorize) {
    if (from.isNull() || to.isNull() || from==to || id.isNull() || cipher.size()<2 || cipher.size()>45000)
        return "invalid_envelope";
    const timing::Scope measure(timing::Step::Spool);
    if (!active || !db.transaction()) return "spool_storage";
    auto finish=[this](QString error) {
        if (error.isEmpty() && db.commit()) return error;
        db.rollback();
        return error.isEmpty() ? QStringLiteral("spool_storage") : error;
    };
    if (!sweep(now)) return finish("spool_storage");
    const auto sender=from.toRfc4122(), recipient=to.toRfc4122(), message=id.toRfc4122();
    const auto digest=QCryptographicHash::hash(cipher,QCryptographicHash::Sha256);
    const auto context=route.isEmpty() ? QByteArray("") : QJsonDocument(route).toJson(QJsonDocument::Compact);
    QSqlQuery query(db);
    query.prepare("SELECT recipient,digest,terminal,route FROM envelopes WHERE sender=? AND message=?");
    query.addBindValue(sender); query.addBindValue(message);
    if (!query.exec()) return finish("spool_storage");
    if (query.next()) {
        const bool same=query.value(0).toByteArray()==recipient && query.value(1).toByteArray()==digest &&
                        query.value(3).toByteArray()==context;
        const int terminal=query.value(2).toInt();
        query.finish();
        if (!same) return finish("message_conflict");
        if (terminal) {
            const auto issue=finish({});
            if (!issue.isEmpty()) return issue;
            if (terminal==1) return "message_expired";
            return terminal==2 ? QStringLiteral("device_replaced") : QStringLiteral("group_revoked");
        }
        return finish({});
    }
    query.finish();
    if (authorize) {
        const auto issue=authorize(db);
        if (!issue.isEmpty()) return finish(issue);
    }
    query.prepare(R"sql(INSERT INTO envelopes(sender,message,recipient,digest,cipher,expiry,route)
        SELECT ?,?,?,?,?,?,? WHERE (SELECT count(*) FROM envelopes)<65536
        AND (SELECT count(*) FROM envelopes WHERE cipher IS NOT NULL)<4096
        AND (SELECT count(*) FROM envelopes WHERE recipient=? AND cipher IS NOT NULL)<?
        AND (SELECT count(*) FROM envelopes WHERE sender=? AND cipher IS NOT NULL)<?)sql");
    for (const auto &value : QList<QVariant>{sender,message,recipient,digest,cipher,now+lifetime,context,
                                            recipient,capacity,sender,capacity}) query.addBindValue(value);
    if (!query.exec()) return finish("spool_storage");
    return finish(query.numRowsAffected()==1 ? QString{} : QStringLiteral("queue_full"));
}

QList<Spool::Envelope> Spool::fetch(const QUuid &to,qint64 now) {
    QSqlQuery query(db);
    query.prepare("SELECT sender,message,cipher,route FROM envelopes WHERE recipient=? AND expiry>? "
                  "AND cipher IS NOT NULL ORDER BY rowid LIMIT 256");
    query.addBindValue(to.toRfc4122()); query.addBindValue(now);
    QList<Envelope> rows;
    if (active && query.exec()) while (query.next()) {
        const auto bytes=query.value(3).toByteArray();
        auto route=QJsonDocument::fromJson(bytes).object();
        if (!bytes.isEmpty() && route.isEmpty()) route.insert("invalid",true);
        rows.append({QUuid::fromRfc4122(query.value(0).toByteArray()),QUuid::fromRfc4122(query.value(1).toByteArray()),
                     query.value(2).toByteArray(),route});
    }
    return rows;
}

bool Spool::retireGroup(const QUuid &to,const QUuid &from,const QUuid &id,qint64 now) {
    QSqlQuery query(db);
    query.prepare("UPDATE envelopes SET cipher=NULL,terminal=3,expiry=? WHERE recipient=? AND sender=? "
                  "AND message=? AND terminal=0 AND length(route)>0 AND cipher IS NOT NULL");
    for (const auto &value : QList<QVariant>{now+lifetime,to.toRfc4122(),from.toRfc4122(),id.toRfc4122()})
        query.addBindValue(value);
    return active && query.exec();
}

bool Spool::consume(const QUuid &to,const QUuid &from,const QUuid &id) {
    const timing::Scope measure(timing::Step::Consume);
    QSqlQuery query(db);
    query.prepare("UPDATE envelopes SET cipher=NULL WHERE recipient=? AND sender=? AND message=? AND terminal=0");
    query.addBindValue(to.toRfc4122()); query.addBindValue(from.toRfc4122()); query.addBindValue(id.toRfc4122());
    return active && query.exec() && query.numRowsAffected()==1;
}

Spool::State Spool::status(const QUuid &from,const QUuid &to,const QUuid &id) {
    QSqlQuery query(db);
    query.prepare("SELECT terminal,cipher IS NOT NULL FROM envelopes WHERE sender=? AND recipient=? AND message=?");
    query.addBindValue(from.toRfc4122());
    query.addBindValue(to.toRfc4122());
    query.addBindValue(id.toRfc4122());
    if (!active || !query.exec()) return {{},"spool_storage"};
    if (!query.next()) return query.lastError().isValid() ? State{{},"spool_storage"} : State{"unknown",{}};
    switch (query.value(0).toInt()) {
    case 1: return {"message_expired",{}};
    case 2: return {"device_replaced",{}};
    case 3: return {"group_revoked",{}};
    default: return {query.value(1).toBool() ? QStringLiteral("queued") : QStringLiteral("unknown"),{}};
    }
}
