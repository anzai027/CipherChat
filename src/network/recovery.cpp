#include "accounts.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QSqlQuery>
#include <sodium.h>

QByteArray Accounts::recovery(const QString &user) {
    if (!active) return {};
    QByteArray code(24,Qt::Uninitialized);
    randombytes_buf(code.data(),code.size());
    const auto digest=QCryptographicHash::hash(code,QCryptographicHash::Sha256);
    QSqlQuery query(db);
    query.prepare(R"sql(INSERT INTO recovery(account,digest,expires)
        SELECT id,?,? FROM accounts WHERE username=?
        ON CONFLICT(account) DO UPDATE SET digest=excluded.digest,expires=excluded.expires)sql");
    query.addBindValue(digest);
    query.addBindValue(QDateTime::currentSecsSinceEpoch()+30*60);
    query.addBindValue(user.toLower());
    if (query.exec() && query.numRowsAffected()==1) return code;
    sodium_memzero(code.data(),code.size());
    return {};
}

bool Accounts::replace(const QUuid &id,int device,const QByteArray &key,const QByteArray &code) {
    if (!active || id.isNull() || device<1 || device>127 || key.size()!=33 || code.size()!=24 || !db.transaction())
        return false;
    const auto account=id.toRfc4122();
    QSqlQuery query(db);
    auto step=[&](const QString &sql,const QList<QVariant> &args) {
        if (!query.prepare(sql)) return false;
        for (const auto &arg : args) query.addBindValue(arg);
        return query.exec();
    };
    const auto digest=QCryptographicHash::hash(code,QCryptographicHash::Sha256);
    if (!step("DELETE FROM recovery WHERE account=? AND digest=? AND expires>?",
              {account,digest,QDateTime::currentSecsSinceEpoch()}) || query.numRowsAffected()!=1 ||
        !step("UPDATE accounts SET identity=?,device=? WHERE id=? AND identity<>?",
              {key,device,account,key}) || query.numRowsAffected()!=1 ||
        !step("DELETE FROM bundles WHERE account=? OR claimant=?",{account,account}) ||
        !step("UPDATE devices SET identity=?,device=? WHERE account=?",{key,device,account}) ||
        !step("DELETE FROM envelopes WHERE sender=? OR recipient=?",{account,account}) ||
        !revoke(id) || !db.commit()) {
        db.rollback();
        return false;
    }
    return true;
}
