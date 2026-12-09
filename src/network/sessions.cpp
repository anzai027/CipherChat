#include "accounts.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QSqlQuery>
#include <sodium.h>

bool Accounts::createSessions() {
    QSqlQuery query(db);
    return query.exec(R"sql(CREATE TABLE IF NOT EXISTS sessions(
        account BLOB PRIMARY KEY REFERENCES accounts(id), digest BLOB NOT NULL, expires INTEGER NOT NULL
    ))sql") && query.exec(R"sql(CREATE TABLE IF NOT EXISTS recovery(
        account BLOB PRIMARY KEY REFERENCES accounts(id), digest BLOB NOT NULL, expires INTEGER NOT NULL
    ))sql");
}

QByteArray Accounts::session(const QUuid &id) {
    if (!active) return {};
    QByteArray secret(32,Qt::Uninitialized);
    randombytes_buf(secret.data(),secret.size());
    const auto digest=QCryptographicHash::hash(secret,QCryptographicHash::Sha256);
    QSqlQuery query(db);
    query.prepare("INSERT INTO sessions(account,digest,expires) VALUES(?,?,?) "
                  "ON CONFLICT(account) DO UPDATE SET digest=excluded.digest,expires=excluded.expires");
    query.addBindValue(id.toRfc4122());
    query.addBindValue(digest);
    query.addBindValue(QDateTime::currentSecsSinceEpoch()+24*60*60);
    if (query.exec()) return secret;
    sodium_memzero(secret.data(),secret.size());
    return {};
}

bool Accounts::resume(const QUuid &id,int device,const QByteArray &key,const QByteArray &secret) {
    if (!active || secret.size()!=32 || key.size()!=33) return false;
    QSqlQuery query(db);
    query.prepare("SELECT s.digest FROM sessions s JOIN accounts a ON a.id=s.account "
                  "WHERE a.id=? AND a.device=? AND a.identity=? AND s.expires>?");
    query.addBindValue(id.toRfc4122());
    query.addBindValue(device);
    query.addBindValue(key);
    query.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!query.exec() || !query.next()) return false;
    const auto expected=query.value(0).toByteArray();
    const auto digest=QCryptographicHash::hash(secret,QCryptographicHash::Sha256);
    return expected.size()==digest.size() && sodium_memcmp(expected.constData(),digest.constData(),digest.size())==0;
}

bool Accounts::revoke(const QUuid &id) {
    QSqlQuery query(db);
    query.prepare("DELETE FROM sessions WHERE account=?");
    query.addBindValue(id.toRfc4122());
    return active && query.exec();
}
