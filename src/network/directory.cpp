#include "directory.h"
#include "engine.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSqlError>
#include <QSqlQuery>

namespace {
Q_LOGGING_CATEGORY(prekeys, "cipherchat.prekeys", QtWarningMsg)

QString sqlError(const char *stage, const QSqlError &error) {
    const int code = error.nativeErrorCode().toInt() & 255;
    qCWarning(prekeys) << "stage=" << stage << "sqlite=" << code;
    return code == 5 || code == 6 ? QStringLiteral("prekey_busy") : QStringLiteral("prekey_storage");
}
}

Directory::Directory(const QString &path)
    : db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString())) {
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1000");
    if (!db.open()) return;
    QSqlQuery query(db);
    active = query.exec("PRAGMA foreign_keys = ON") &&
        query.exec("CREATE TABLE IF NOT EXISTS devices(account BLOB PRIMARY KEY, device INTEGER NOT NULL, identity BLOB UNIQUE NOT NULL)") &&
        query.exec("CREATE TABLE IF NOT EXISTS retired_claims(identity BLOB, claimant BLOB, request BLOB, expiry INTEGER NOT NULL, PRIMARY KEY(identity,claimant,request))") &&
        query.exec("CREATE TABLE IF NOT EXISTS epochs(identity BLOB PRIMARY KEY, generation INTEGER NOT NULL, last INTEGER NOT NULL, signedkey BLOB NOT NULL)") &&
        query.exec("CREATE TABLE IF NOT EXISTS bundles(account BLOB REFERENCES devices(account), slot INTEGER, material BLOB NOT NULL, claimant BLOB REFERENCES devices(account), request BLOB, PRIMARY KEY(account,slot), UNIQUE(account,claimant,request))");
}

Directory::~Directory() {
    const auto name = db.connectionName();
    db.close();
    db = {};
    QSqlDatabase::removeDatabase(name);
}

bool Directory::bind(const QUuid &account, int device, const QByteArray &identity) {
    if (!active || account.isNull() || device < 1 || device > 127 || identity.size() != 33) return false;
    QSqlQuery query(db);
    query.prepare("INSERT OR IGNORE INTO devices(account,device,identity) SELECT ?,?,? WHERE (SELECT COUNT(*) FROM devices)<4096");
    query.addBindValue(account.toRfc4122());
    query.addBindValue(device);
    query.addBindValue(identity);
    if (!query.exec()) return false;
    query.prepare("SELECT 1 FROM devices WHERE account=? AND device=? AND identity=?");
    query.addBindValue(account.toRfc4122());
    query.addBindValue(device);
    query.addBindValue(identity);
    return query.exec() && query.next();
}

qint64 Directory::slot(const QByteArray &key, const QByteArray &bundle) {
    if (bundle.size() > 16384) return 0;
    const auto object = QJsonDocument::fromJson(bundle).object();
    const bool modern=object.contains("generation");
    if (modern && object.value("generation").toInteger()<2) return 0;
    return object.size()==(modern ? 9 : 8) && CryptoEngine::validBundle(key,bundle) ?
        object.value("slot").toInteger() : 0;
}

bool Directory::contains(const QUuid &account,const QByteArray &key,const QByteArray &bundle) {
    QSqlQuery query(db);
    query.prepare("SELECT 1 FROM bundles JOIN devices USING(account) WHERE account=? AND identity=? AND slot=? AND material=?");
    query.addBindValue(account.toRfc4122());
    query.addBindValue(key);
    query.addBindValue(slot(key,bundle));
    query.addBindValue(bundle);
    return query.exec() && query.next();
}

qint64 Directory::generation(const QUuid &account) {
    QSqlQuery query(db);
    query.prepare("SELECT COALESCE(e.generation,1) FROM devices d LEFT JOIN epochs e ON d.identity=e.identity WHERE d.account=?");
    query.addBindValue(account.toRfc4122());
    return query.exec() && query.next() ? query.value(0).toLongLong() : -1;
}

QString Directory::upload(const QUuid &account, const QByteArray &key, const QByteArray &bundle) {
    if (!active) return "prekey_storage";
    const auto number = slot(key,bundle);
    if (account.isNull() || !number) return "invalid_bundle";
    const auto object=QJsonDocument::fromJson(bundle).object();
    const auto next=object.value("generation").toInteger(1);
    const auto signing=QJsonDocument(object.value("signed").toArray()).toJson(QJsonDocument::Compact);
    const auto owner=account.toRfc4122();
    QSqlQuery query(db);
    if (!query.exec("BEGIN IMMEDIATE")) return sqlError("upload_begin",query.lastError());
    auto rollback=[&](QString error) {
        query.finish();
        if (!db.rollback()) return QStringLiteral("prekey_storage");
        return error;
    };
    auto step=[&](QString sql,QList<QVariant> params) {
        if (!query.prepare(sql)) return false;
        for (const auto &param:params) query.addBindValue(param);
        return query.exec();
    };
    if (!step("SELECT COALESCE(e.generation,1),e.last,e.signedkey,"
              "(SELECT MAX(slot) FROM bundles WHERE account=d.account) FROM devices d "
              "LEFT JOIN epochs e ON d.identity=e.identity WHERE d.account=? AND d.identity=?",{owner,key}))
        return rollback(sqlError("upload_read",query.lastError()));
    const auto reject=QStringLiteral("prekey_upload_rejected");
    if (!query.next()) return rollback(query.lastError().isValid() ? sqlError("upload_next",query.lastError()) : reject);
    const auto previous=query.value(0).toLongLong();
    const auto old=query.value(2).toByteArray();
    if (next<previous || number<=qMax(query.value(1).toLongLong(),query.value(3).toLongLong()) ||
        (!old.isEmpty() && (next==previous)!=(old==signing))) return rollback(reject);
    query.finish();
    if (next>previous) {
        // 旧请求只留有限期去重记录，不能再领取材料。
        if (!step("DELETE FROM retired_claims WHERE expiry<=unixepoch()",{}) ||
            !step("INSERT INTO retired_claims SELECT ?,claimant,request,unixepoch()+1296000 FROM bundles "
                  "WHERE account=? AND claimant IS NOT NULL",{key,owner}) ||
            !step("DELETE FROM bundles WHERE account=?",{owner}))
            return rollback(sqlError("retire",query.lastError()));
    }
    if (!step("INSERT INTO bundles(account,slot,material) SELECT ?,?,? WHERE "
              "(SELECT COUNT(*) FROM bundles WHERE account=?)<4096 AND "
              "(SELECT COUNT(*) FROM bundles WHERE account=? AND claimant IS NULL)<32",
              {owner,number,bundle,owner,owner}))
        return rollback(sqlError("upload_write",query.lastError()));
    if (query.numRowsAffected()!=1) return rollback(reject);
    if (!step("INSERT INTO epochs(identity,generation,last,signedkey) VALUES(?,?,?,?) "
              "ON CONFLICT(identity) DO UPDATE SET generation=excluded.generation,last=excluded.last,signedkey=excluded.signedkey",
              {key,next,number,signing}))
        return rollback(sqlError("upload_epoch",query.lastError()));
    if (!db.commit()) return rollback(sqlError("upload_commit",db.lastError()));
    qCInfo(prekeys).nospace() << "stage=upload slot=" << number << " saved=true";
    return {};
}

Directory::Claim Directory::claim(const QUuid &owner, const QUuid &requester, const QUuid &request,
                                  const QByteArray &expected) {
    if (!active || owner.isNull() || requester.isNull() || request.isNull() || owner == requester)
        return {{}, "prekey_storage"};
    const auto key = owner.toRfc4122(), peer = requester.toRfc4122(), id = request.toRfc4122();
    QSqlQuery query(db);
    if (!query.exec("BEGIN")) return {{}, sqlError("claim_begin",query.lastError())};
    auto fail = [&](QString error) {
        query.finish();
        if (!query.exec("ROLLBACK")) return Claim{{}, sqlError("claim_rollback",query.lastError())};
        qCInfo(prekeys) << "stage=claim_result result=" << error;
        return Claim{{},error};
    };
    if (!query.prepare("SELECT identity FROM devices WHERE account=?"))
        return fail(sqlError("claim_identity_prepare",query.lastError()));
    query.addBindValue(key);
    if (!query.exec()) return fail(sqlError("claim_identity_read",query.lastError()));
    if (!query.next()) return fail(query.lastError().isValid() ?
        sqlError("claim_identity_next",query.lastError()) : QStringLiteral("prekey_not_ready"));
    const auto identity = query.value(0).toByteArray();
    if (!expected.isEmpty() && expected != identity) return fail("prekey_device_replaced");
    query.finish();
    if (!query.prepare("SELECT 1 FROM retired_claims WHERE identity=? AND claimant=? AND request=? AND expiry>unixepoch()"))
        return fail(sqlError("retired_prepare",query.lastError()));
    for (const auto &v:{identity,peer,id}) query.addBindValue(v);
    if (!query.exec()) return fail(sqlError("retired_read",query.lastError()));
    if (query.next()) return fail("prekey_retired");
    if (query.lastError().isValid()) return fail(sqlError("retired_next",query.lastError()));
    query.finish();
    if (!query.prepare("UPDATE bundles SET claimant=?,request=? WHERE account=? AND slot=("
                       "SELECT MIN(slot) FROM bundles WHERE account=? AND claimant IS NULL) AND "
                       "NOT EXISTS(SELECT 1 FROM bundles WHERE account=? AND claimant=? AND request=?)"))
        return fail(sqlError("claim_reserve_prepare",query.lastError()));
    for (const auto &v : {peer,id,key,key,key,peer,id}) query.addBindValue(v);
    if (!query.exec()) return fail(sqlError("claim_reserve",query.lastError()));
    const auto reserved = query.numRowsAffected();
    if (!query.prepare("SELECT material FROM bundles WHERE account=? AND claimant=? AND request=?"))
        return fail(sqlError("claim_select_prepare",query.lastError()));
    for (const auto &v : {key,peer,id}) query.addBindValue(v);
    if (!query.exec()) return fail(sqlError("claim_select",query.lastError()));
    if (!query.next()) {
        if (query.lastError().isValid()) return fail(sqlError("claim_next",query.lastError()));
        return fail(reserved ? QStringLiteral("prekey_storage") : QStringLiteral("no_prekey"));
    }
    const auto material = query.value(0).toByteArray();
    if (!slot(identity,material)) return fail("prekey_invalid_material");
    query.finish();
    if (!query.exec("COMMIT")) return fail(sqlError("claim_commit",query.lastError()));
    qCInfo(prekeys) << "stage=claim_commit reserved=" << reserved;
    return {material,{}};
}

int Directory::available(const QUuid &account) {
    QSqlQuery query(db);
    query.prepare("SELECT COUNT(*) FROM bundles WHERE account=? AND claimant IS NULL");
    query.addBindValue(account.toRfc4122());
    return query.exec() && query.next() ? query.value(0).toInt() : -1;
}
