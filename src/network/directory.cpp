#include "directory.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSqlError>
#include <QSqlQuery>

namespace {
Q_LOGGING_CATEGORY(prekeys, "cipherchat.prekeys", QtWarningMsg)

QByteArray octets(const QJsonValue &value, int size) {
    const auto array = value.toArray();
    if (array.size() != size) return {};
    QByteArray bytes;
    for (const auto &item : array) {
        const auto n = item.toInt(-1);
        if (n < 0 || n > 255) return {};
        bytes.append(char(n));
    }
    return bytes;
}
}

Directory::Directory(const QString &path)
    : db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString())) {
    db.setDatabaseName(path);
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

bool Directory::upload(const QUuid &account, const QByteArray &bundle) {
    if (!active || account.isNull() || bundle.size() > 16384) return false;
    const auto object = QJsonDocument::fromJson(bundle).object();
    const auto slot = object.value("slot").toInteger();
    const auto registration = object.value("registration").toInt();
    if (object.size() != 8 || slot < 2 || slot > UINT32_MAX || registration < 1 || registration >= 16384 ||
        octets(object.value("single"),33).isEmpty() || octets(object.value("signed"),33).isEmpty() ||
        octets(object.value("signature"),64).isEmpty() || octets(object.value("proof"),64).isEmpty() ||
        octets(object.value("kyber"),1569).isEmpty()) return false;
    const auto key = octets(object.value("identity"),33);
    if (key.isEmpty()) return false;
    QSqlQuery query(db);
    query.prepare("INSERT INTO bundles(account,slot,material) SELECT account,?,? FROM devices d WHERE account=? AND identity=? AND (SELECT COUNT(*) FROM bundles b WHERE b.account=d.account)<4096 AND (SELECT COUNT(*) FROM bundles b WHERE b.account=d.account AND claimant IS NULL)<32");
    query.addBindValue(slot);
    query.addBindValue(QJsonDocument(object).toJson(QJsonDocument::Compact));
    query.addBindValue(account.toRfc4122());
    query.addBindValue(key);
    const bool saved = query.exec() && query.numRowsAffected() == 1;
    qCInfo(prekeys).nospace() << "stage=upload slot=" << slot
        << " saved=" << saved << " sqlite=" << query.lastError().nativeErrorCode();
    return saved;
}

QByteArray Directory::claim(const QUuid &owner, const QUuid &requester, const QUuid &request) {
    if (!active || owner.isNull() || requester.isNull() || request.isNull() || owner == requester)
        return {};
    if (!db.transaction()) {
        qCWarning(prekeys) << "stage=claim_begin sqlite=" << db.lastError().nativeErrorCode();
        return {};
    }
    const auto key = owner.toRfc4122(), peer = requester.toRfc4122(), id = request.toRfc4122();
    QSqlQuery query(db);
    query.prepare("UPDATE bundles SET claimant=?,request=? WHERE account=? AND slot=("
                  "SELECT MIN(slot) FROM bundles WHERE account=? AND claimant IS NULL) AND "
                  "NOT EXISTS(SELECT 1 FROM bundles WHERE account=? AND claimant=? AND request=?)");
    for (const auto &v : {peer,id,key,key,key,peer,id}) query.addBindValue(v);
    if (query.exec()) {
        const auto reserved = query.numRowsAffected();
        query.prepare("SELECT material FROM bundles WHERE account=? AND claimant=? AND request=?");
        for (const auto &v : {key,peer,id}) query.addBindValue(v);
        if (query.exec() && query.next()) {
            const auto material = query.value(0).toByteArray();
            query.finish();
            if (db.commit()) {
                qCInfo(prekeys) << "stage=claim_commit reserved=" << reserved;
                return material;
            }
            qCWarning(prekeys) << "stage=claim_commit sqlite=" << db.lastError().nativeErrorCode();
        } else {
            qCInfo(prekeys) << "stage=claim_select reserved=" << reserved
                           << "sqlite=" << query.lastError().nativeErrorCode();
        }
    } else {
        qCWarning(prekeys) << "stage=claim_reserve sqlite=" << query.lastError().nativeErrorCode();
    }
    db.rollback();
    return {};
}

int Directory::available(const QUuid &account) {
    QSqlQuery query(db);
    query.prepare("SELECT COUNT(*) FROM bundles WHERE account=? AND claimant IS NULL");
    query.addBindValue(account.toRfc4122());
    return query.exec() && query.next() ? query.value(0).toInt() : -1;
}
