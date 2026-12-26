#include "accounts.h"
#include "directory.h"
#include "spool.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSqlError>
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

namespace {
Q_LOGGING_CATEGORY(recoveryLog, "cipherchat.recovery", QtWarningMsg)
}

QString Accounts::replace(const QUuid &id,int device,const QByteArray &key,const QByteArray &code,
                          const QList<QByteArray> &bundles) {
    if (id.isNull() || device<1 || device>127 || key.size()!=33 || code.size()!=24)
        return "invalid_recovery";
    if (bundles.size()!=2) return "invalid_bundle";
    const auto first=Directory::slot(key,bundles[0]), second=Directory::slot(key,bundles[1]);
    const auto a=QJsonDocument::fromJson(bundles[0]).object();
    const auto b=QJsonDocument::fromJson(bundles[1]).object();
    if (a.value("generation")!=b.value("generation") || a.value("signed")!=b.value("signed"))
        return "invalid_bundle";
    if (!first || !second || first==second) return "invalid_bundle";
    QSqlQuery query(db);
    if (!active || !query.exec("BEGIN")) {
        qCWarning(recoveryLog) << "stage=begin sqlite=" << query.lastError().nativeErrorCode().toInt();
        return "recovery_storage";
    }
    const auto account=id.toRfc4122();
    auto step=[&](const char *stage,const QString &sql,const QList<QVariant> &args,bool row=false) {
        if (query.prepare(sql)) {
            for (const auto &arg : args) query.addBindValue(arg);
            if (query.exec() && (!row || query.numRowsAffected()==1)) return true;
        }
        qCWarning(recoveryLog) << "stage=" << stage << "sqlite=" << query.lastError().nativeErrorCode().toInt();
        return false;
    };
    auto fail=[&](QString reason) {
        query.finish();
        if (!query.exec("ROLLBACK"))
            qCWarning(recoveryLog) << "stage=rollback sqlite=" << query.lastError().nativeErrorCode().toInt();
        return reason;
    };
    const auto digest=QCryptographicHash::hash(code,QCryptographicHash::Sha256);
    if (!step("code","DELETE FROM recovery WHERE account=? AND digest=? AND expires>?",
              {account,digest,QDateTime::currentSecsSinceEpoch()})) return fail("recovery_storage");
    if (query.numRowsAffected()!=1) return fail("invalid_recovery");
    if (!step("retired_check","SELECT 1 FROM retired_devices WHERE identity=?",{key}))
        return fail("recovery_storage");
    if (query.next()) return fail("invalid_recovery");
    if (query.lastError().isValid()) return fail("recovery_storage");
    if (!step("retire","INSERT INTO retired_devices(identity,account) SELECT identity,id FROM accounts "
              "WHERE id=? AND identity<>?",{account,key},true) ||
        !step("identity","UPDATE accounts SET identity=?,device=?,generation=generation+1 WHERE id=? AND identity<>?",
              {key,device,account,key},true) ||
        !step("old_bundles","DELETE FROM bundles WHERE account=? OR claimant=?",{account,account}) ||
        !step("device","INSERT INTO devices(account,device,identity) VALUES(?,?,?) "
              "ON CONFLICT(account) DO UPDATE SET device=excluded.device,identity=excluded.identity",
              {account,device,key},true) ||
        !step("old_sender","DELETE FROM envelopes WHERE sender=?",{account}) ||
        !step("old_ciphertext","UPDATE envelopes SET cipher=NULL,terminal=2,expiry=? "
              "WHERE recipient=? AND cipher IS NOT NULL",
              {QDateTime::currentSecsSinceEpoch()+Spool::lifetime,account}) ||
        !revoke(id)) return fail("recovery_storage");
    for (int i=0;i<bundles.size();++i) {
        if (!step("initial_bundle","INSERT INTO bundles(account,slot,material) VALUES(?,?,?)",
                  {account,i==0 ? first : second,bundles[i]},true)) return fail("recovery_storage");
    }
    if (!step("initial_epoch","INSERT INTO epochs(identity,generation,last,signedkey) VALUES(?,?,?,?)",
              {key,a.value("generation").toInteger(1),qMax(first,second),
               QJsonDocument(a.value("signed").toArray()).toJson(QJsonDocument::Compact)},true))
        return fail("recovery_storage");
    if (!query.exec("COMMIT")) {
        qCWarning(recoveryLog) << "stage=commit sqlite=" << query.lastError().nativeErrorCode().toInt();
        return fail("recovery_storage");
    }
    qCInfo(recoveryLog) << "stage=commit stock=2";
    return {};
}
