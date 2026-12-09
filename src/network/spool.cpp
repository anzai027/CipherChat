#include "spool.h"
#include "timing.h"
#include <QCryptographicHash>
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
            digest BLOB NOT NULL, cipher BLOB, expiry INTEGER NOT NULL,
            UNIQUE(sender,message)
        ))sql") &&
        query.exec("CREATE INDEX IF NOT EXISTS inbox ON envelopes(recipient) WHERE cipher IS NOT NULL") &&
        query.exec("CREATE INDEX IF NOT EXISTS outbox ON envelopes(sender) WHERE cipher IS NOT NULL") &&
        query.exec("CREATE INDEX IF NOT EXISTS expiry ON envelopes(expiry)");
}

Spool::~Spool() {
    const auto name=db.connectionName();
    db.close();
    db={};
    QSqlDatabase::removeDatabase(name);
}

bool Spool::expire(qint64 now) {
    QSqlQuery query(db);
    query.prepare("DELETE FROM envelopes WHERE expiry<=?");
    query.addBindValue(now);
    return active && query.exec();
}

QString Spool::save(const QUuid &from,const QUuid &to,const QUuid &id,const QByteArray &cipher,qint64 now) {
    if (from.isNull() || to.isNull() || from==to || id.isNull() || cipher.size()<2 || cipher.size()>45000)
        return "invalid_envelope";
    const timing::Scope measure(timing::Step::Spool);
    if (!active || !db.transaction()) return "spool_storage";
    auto finish=[this](QString error) {
        if (error.isEmpty() && db.commit()) return error;
        db.rollback();
        return error.isEmpty() ? QStringLiteral("spool_storage") : error;
    };
    if (!expire(now)) return finish("spool_storage");
    const auto sender=from.toRfc4122(), recipient=to.toRfc4122(), message=id.toRfc4122();
    const auto digest=QCryptographicHash::hash(cipher,QCryptographicHash::Sha256);
    QSqlQuery query(db);
    query.prepare("SELECT recipient,digest FROM envelopes WHERE sender=? AND message=?");
    query.addBindValue(sender); query.addBindValue(message);
    if (!query.exec()) return finish("spool_storage");
    if (query.next()) {
        const bool same=query.value(0).toByteArray()==recipient && query.value(1).toByteArray()==digest;
        query.finish();
        return finish(same ? QString{} : QStringLiteral("message_conflict"));
    }
    query.finish();
    query.prepare(R"sql(INSERT INTO envelopes(sender,message,recipient,digest,cipher,expiry)
        SELECT ?,?,?,?,?,? WHERE (SELECT count(*) FROM envelopes)<65536
        AND (SELECT count(*) FROM envelopes WHERE cipher IS NOT NULL)<4096
        AND (SELECT count(*) FROM envelopes WHERE recipient=? AND cipher IS NOT NULL)<?
        AND (SELECT count(*) FROM envelopes WHERE sender=? AND cipher IS NOT NULL)<?)sql");
    for (const auto &value : QList<QVariant>{sender,message,recipient,digest,cipher,now+lifetime,
                                            recipient,capacity,sender,capacity}) query.addBindValue(value);
    if (!query.exec()) return finish("spool_storage");
    return finish(query.numRowsAffected()==1 ? QString{} : QStringLiteral("queue_full"));
}

QList<Spool::Envelope> Spool::fetch(const QUuid &to,qint64 now) {
    QSqlQuery query(db);
    query.prepare("SELECT sender,message,cipher FROM envelopes WHERE recipient=? AND expiry>? "
                  "AND cipher IS NOT NULL ORDER BY rowid LIMIT 256");
    query.addBindValue(to.toRfc4122()); query.addBindValue(now);
    QList<Envelope> rows;
    if (active && query.exec()) while (query.next())
        rows.append({QUuid::fromRfc4122(query.value(0).toByteArray()),QUuid::fromRfc4122(query.value(1).toByteArray()),
                     query.value(2).toByteArray()});
    return rows;
}

bool Spool::consume(const QUuid &to,const QUuid &from,const QUuid &id) {
    QSqlQuery query(db);
    query.prepare("UPDATE envelopes SET cipher=NULL WHERE recipient=? AND sender=? AND message=?");
    query.addBindValue(to.toRfc4122()); query.addBindValue(from.toRfc4122()); query.addBindValue(id.toRfc4122());
    return active && query.exec() && query.numRowsAffected()==1;
}
