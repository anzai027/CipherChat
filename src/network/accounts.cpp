#include "accounts.h"

#include <QRegularExpression>
#include <QCryptographicHash>
#include <QDateTime>
#include <QSqlQuery>
#include <QSqlError>
#include <sodium.h>

namespace {
QString username(const QString &user) {
    static const QRegularExpression pattern("^[A-Za-z0-9_]{3,24}\\z");
    return pattern.match(user).hasMatch() ? user.toLower() : QString{};
}

bool valid(const QByteArray &password) {
    return password.size() >= 12 && password.size() <= 256;
}

QByteArray hash(const QByteArray &password) {
    QByteArray result(crypto_pwhash_STRBYTES, '\0');
    if (crypto_pwhash_str_alg(result.data(), password.constData(), password.size(), 3,
                             64 * 1024 * 1024, crypto_pwhash_ALG_ARGON2ID13) != 0) return {};
    result.truncate(qstrlen(result.constData()));
    return result;
}

bool verify(const QByteArray &stored, const QByteArray &password) {
    return valid(password) && stored.startsWith("$argon2id$") && stored.size() < crypto_pwhash_STRBYTES &&
           crypto_pwhash_str_verify(stored.constData(), password.constData(), password.size()) == 0;
}
}

Accounts::Accounts(const QString &path)
    : db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString())) {
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1000");
    if (sodium_init() < 0 || !db.open()) return;
    QByteArray random(32, '\0');
    randombytes_buf(random.data(), random.size());
    dummy = hash(random);
    sodium_memzero(random.data(), random.size());
    QSqlQuery query(db);
    active = !dummy.isEmpty() && query.exec("PRAGMA foreign_keys=ON") &&
        query.exec(R"sql(CREATE TABLE IF NOT EXISTS accounts(
            id BLOB PRIMARY KEY NOT NULL, username TEXT NOT NULL UNIQUE,
            device INTEGER NOT NULL CHECK(device BETWEEN 1 AND 127),
            identity BLOB NOT NULL UNIQUE CHECK(length(identity)=33),
            password BLOB NOT NULL, name TEXT NOT NULL,
            avatar TEXT NOT NULL DEFAULT '', bio TEXT NOT NULL DEFAULT '',
            generation INTEGER NOT NULL DEFAULT 1
        ))sql") && query.exec("CREATE TABLE IF NOT EXISTS retired_devices("
                              "identity BLOB PRIMARY KEY NOT NULL CHECK(length(identity)=33),"
                              "account BLOB NOT NULL REFERENCES accounts(id))") &&
          createRelations() && createSessions();
    if (active && !query.exec("SELECT generation FROM accounts LIMIT 0"))
        active = query.exec("ALTER TABLE accounts ADD COLUMN generation INTEGER NOT NULL DEFAULT 1");
}

Accounts::~Accounts() {
    const auto name = db.connectionName();
    db.close();
    db = {};
    QSqlDatabase::removeDatabase(name);
}

QString Accounts::enroll(const QUuid &id, int device, const QByteArray &key, const QString &user,
                        const QString &name, const QByteArray &password) {
    if (!active) return "account_storage";
    const auto normalized = username(user);
    if (id.isNull() || device < 1 || device > 127 || key.size() != 33 || normalized.isEmpty() ||
        name.isEmpty() || name.size() > 24 || !valid(password)) return "invalid_registration";
    return finish(id,device,key,user,name,hash(password),true);
}

QByteArray Accounts::credential(const QString &user) {
    if (!active) return {};
    QSqlQuery query(db);
    query.prepare("SELECT password FROM accounts WHERE username=?");
    query.addBindValue(username(user));
    if (!query.exec()) return {};
    if (query.next()) return query.value(0).toByteArray();
    return query.lastError().isValid() ? QByteArray{} : dummy;
}

QByteArray Accounts::compute(const QByteArray &digest,QByteArray password,bool create) {
    QByteArray result;
    if (valid(password)) {
        if (create) result=hash(password);
        else if (verify(digest,password)) result=digest;
    }
    sodium_memzero(password.data(),password.size());
    return result;
}

QString Accounts::finish(const QUuid &id,int device,const QByteArray &key,const QString &user,
                         const QString &name,const QByteArray &digest,bool create) {
    if (!active) return "account_storage";
    const auto normalized=username(user);
    if (!create) {
        if (digest.isEmpty()) return "invalid_credentials";
        QSqlQuery query(db);
        query.prepare("SELECT id,device,identity FROM accounts WHERE username=? AND password=?");
        query.addBindValue(normalized);
        query.addBindValue(digest);
        if (!query.exec()) return "account_storage";
        if (!query.next()) return "invalid_credentials";
        if (query.value(0).toByteArray()!=id.toRfc4122() || query.value(1).toInt()!=device ||
            query.value(2).toByteArray()!=key) return "account_device_conflict";
        return {};
    }
    if (id.isNull() || device<1 || device>127 || key.size()!=33 || normalized.isEmpty() ||
        name.isEmpty() || name.size()>24) return "invalid_registration";
    if (digest.isEmpty()) return "account_storage";
    QSqlQuery query(db);
    query.prepare("INSERT OR IGNORE INTO accounts(id,username,device,identity,password,name) "
                  "SELECT ?,?,?,?,?,? WHERE (SELECT COUNT(*) FROM accounts)<4096 "
                  "AND NOT EXISTS(SELECT 1 FROM retired_devices WHERE identity=?)");
    for (const auto &value : QList<QVariant>{id.toRfc4122(), normalized, device, key, digest, name, key})
        query.addBindValue(value);
    if (!query.exec()) return "account_storage";
    return query.numRowsAffected() == 1 ? QString{} : QStringLiteral("registration_unavailable");
}

QString Accounts::login(const QUuid &id, int device, const QByteArray &key,
                       const QString &user, const QByteArray &password) {
    const auto stored=credential(user);
    if (stored.isEmpty()) return "account_storage";
    return finish(id,device,key,user,{},compute(stored,password,false),false);
}

QUuid Accounts::recoveryAccount(const QString &user,const QByteArray &password,const QByteArray &code) {
    if (!active || code.size()!=24) return {};
    QSqlQuery query(db);
    query.prepare("SELECT a.id,a.password,r.digest FROM accounts a JOIN recovery r ON r.account=a.id "
                  "WHERE a.username=? AND r.expires>?");
    query.addBindValue(username(user));
    query.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!query.exec()) return {};
    const bool exists=query.next();
    if (!verify(exists ? query.value(1).toByteArray() : dummy,password) || !exists) return {};
    const auto digest=QCryptographicHash::hash(code,QCryptographicHash::Sha256);
    const auto expected=query.value(2).toByteArray();
    if (expected.size()!=digest.size() || sodium_memcmp(expected.constData(),digest.constData(),digest.size())!=0)
        return {};
    return QUuid::fromRfc4122(query.value(0).toByteArray());
}

QString Accounts::change(const QUuid &id, const QByteArray &previous, const QByteArray &password) {
    if (!active) return "account_storage";
    if (!valid(password)) return "invalid_password";
    QSqlQuery query(db);
    query.prepare("SELECT password FROM accounts WHERE id=?");
    query.addBindValue(id.toRfc4122());
    if (!query.exec() || !query.next()) return "account_storage";
    const auto stored = query.value(0).toByteArray();
    query.finish();
    if (!verify(stored, previous)) return "invalid_credentials";
    const auto digest = hash(password);
    if (digest.isEmpty()) return "account_storage";
    if (!db.transaction()) return "account_storage";
    query.prepare("UPDATE accounts SET password=? WHERE id=? AND password=?");
    query.addBindValue(digest);
    query.addBindValue(id.toRfc4122());
    query.addBindValue(stored);
    if (!query.exec() || query.numRowsAffected()!=1 || !revoke(id) || !db.commit()) {
        db.rollback();
        return "account_storage";
    }
    return {};
}

QJsonObject Accounts::profile(const QUuid &id) {
    QSqlQuery query(db);
    query.prepare("SELECT username,name,avatar,bio,device,identity,generation FROM accounts WHERE id=?");
    query.addBindValue(id.toRfc4122());
    if (!active || !query.exec() || !query.next()) return {};
    return {{"account",id.toString(QUuid::WithoutBraces)},{"username",query.value(0).toString()},
            {"name",query.value(1).toString()},{"avatar",query.value(2).toString()},
            {"bio",query.value(3).toString()},{"device",query.value(4).toInt()},
            {"key",QString::fromLatin1(query.value(5).toByteArray().toBase64())},{"generation",query.value(6).toLongLong()}};
}

QString Accounts::update(const QUuid &id, const QString &name, const QString &avatar, const QString &bio) {
    if (!active) return "account_storage";
    static const QRegularExpression nick(QStringLiteral("^[\\p{L}\\p{N}_-]{1,24}\\z"));
    static const QRegularExpression control(QStringLiteral("[\\p{Cc}]"));
    if (!nick.match(name).hasMatch() || avatar.toUtf8().size()>12 || bio.toUtf8().size()>192 ||
        avatar.contains(control) || bio.contains(control)) return "invalid_profile";
    QSqlQuery query(db);
    query.prepare("UPDATE accounts SET name=?,avatar=?,bio=? WHERE id=?");
    query.addBindValue(name);
    query.addBindValue(avatar.isNull() ? QStringLiteral("") : avatar);
    query.addBindValue(bio.isNull() ? QStringLiteral("") : bio);
    query.addBindValue(id.toRfc4122());
    return query.exec() && query.numRowsAffected()==1 ? QString{} : QStringLiteral("account_storage");
}
