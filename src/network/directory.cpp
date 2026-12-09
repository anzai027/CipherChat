#include "directory.h"
#include "engine.h"
#include <QJsonDocument>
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
    return object.size() == 8 && CryptoEngine::validBundle(key,bundle) ? object.value("slot").toInteger() : 0;
}

QString Directory::upload(const QUuid &account, const QByteArray &key, const QByteArray &bundle) {
    if (!active) return "prekey_storage";
    const auto number = slot(key,bundle);
    if (account.isNull() || !number) return "invalid_bundle";
    QSqlQuery query(db);
    if (!query.prepare("INSERT OR IGNORE INTO bundles(account,slot,material) SELECT account,?,? FROM devices d WHERE account=? AND identity=? AND (SELECT COUNT(*) FROM bundles b WHERE b.account=d.account)<4096 AND (SELECT COUNT(*) FROM bundles b WHERE b.account=d.account AND claimant IS NULL)<32"))
        return sqlError("upload_prepare",query.lastError());
    query.addBindValue(number);
    query.addBindValue(bundle);
    query.addBindValue(account.toRfc4122());
    query.addBindValue(key);
    if (!query.exec()) return sqlError("upload_write",query.lastError());
    if (query.numRowsAffected() != 1) return "prekey_upload_rejected";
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
