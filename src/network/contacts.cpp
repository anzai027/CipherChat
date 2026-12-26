#include "accounts.h"
#include <QRegularExpression>
#include <QSqlQuery>

namespace {
bool execute(QSqlQuery &query, const QString &sql, const QList<QVariant> &values) {
    if (!query.prepare(sql)) return false;
    for (const auto &value : values) query.addBindValue(value);
    return query.exec();
}
}

bool Accounts::createRelations() {
    QSqlQuery query(db);
    return query.exec(R"sql(CREATE TABLE IF NOT EXISTS friendships(
        first BLOB NOT NULL REFERENCES accounts(id), second BLOB NOT NULL REFERENCES accounts(id),
        requester BLOB NOT NULL, accepted INTEGER NOT NULL DEFAULT 0,
        CHECK(first<second AND requester IN(first,second) AND accepted IN(0,1)), PRIMARY KEY(first,second)
    ))sql") && query.exec("CREATE INDEX IF NOT EXISTS friends_second ON friendships(second)") &&
    query.exec(R"sql(CREATE TABLE IF NOT EXISTS blocks(
        owner BLOB NOT NULL REFERENCES accounts(id), peer BLOB NOT NULL REFERENCES accounts(id),
        CHECK(owner<>peer), PRIMARY KEY(owner,peer)
    ))sql");
}

bool Accounts::friends(const QUuid &owner, const QUuid &peer) {
    const auto a=owner.toRfc4122(), b=peer.toRfc4122();
    QSqlQuery query(db);
    return active && execute(query,"SELECT 1 FROM friendships WHERE first=? AND second=? AND accepted=1",
                             {std::min(a,b),std::max(a,b)}) && query.next();
}

QJsonObject Accounts::search(const QUuid &owner, const QString &name) {
    static const QRegularExpression pattern("^[A-Za-z0-9_]{3,24}\\z");
    if (!active || !pattern.match(name).hasMatch()) return {};
    const auto id=owner.toRfc4122();
    QSqlQuery query(db);
    if (!execute(query,R"sql(SELECT id,username,name,avatar,bio FROM accounts AS a
        WHERE username=? AND id<>? AND NOT EXISTS (SELECT 1 FROM blocks
            WHERE (owner=? AND peer=a.id) OR (owner=a.id AND peer=?)))sql",
        {name.toLower(),id,id,id}) || !query.next()) return {};
    const auto peer=QUuid::fromRfc4122(query.value(0).toByteArray());
    return {{"account",peer.toString(QUuid::WithoutBraces)},{"username",query.value(1).toString()},
            {"name",query.value(2).toString()},{"avatar",query.value(3).toString()},{"bio",query.value(4).toString()}};
}

QJsonObject Accounts::relations(const QUuid &owner) {
    const auto id=owner.toRfc4122();
    QJsonArray friends, requests, blocks;
    QSqlQuery query(db);
    if (!active || !execute(query,R"sql(SELECT a.id,a.username,a.name,a.avatar,f.accepted,f.requester
        FROM friendships f JOIN accounts a ON a.id=CASE WHEN f.first=? THEN f.second ELSE f.first END
        WHERE f.first=? OR f.second=? ORDER BY a.username LIMIT 64)sql",{id,id,id})) return {};
    while (query.next()) {
        const auto peer=QUuid::fromRfc4122(query.value(0).toByteArray());
        QJsonObject row{{"account",peer.toString(QUuid::WithoutBraces)},{"username",query.value(1).toString()},
                        {"name",query.value(2).toString()},{"avatar",query.value(3).toString()}};
        if (query.value(4).toBool()) friends.append(row);
        else {
            row.insert("incoming",query.value(5).toByteArray()!=id);
            requests.append(row);
        }
    }
    if (!execute(query,"SELECT a.id,a.username,a.name FROM blocks b JOIN accounts a ON a.id=b.peer "
                       "WHERE b.owner=? ORDER BY a.username LIMIT 64",{id})) return {};
    while (query.next())
        blocks.append(QJsonObject{{"account",QUuid::fromRfc4122(query.value(0).toByteArray()).toString(QUuid::WithoutBraces)},
                                   {"username",query.value(1).toString()},{"name",query.value(2).toString()}});
    return {{"friends",friends},{"requests",requests},{"blocks",blocks}};
}

QString Accounts::relate(const QUuid &owner, const QUuid &peer, const QString &action) {
    if (!active) return "account_storage";
    if (owner.isNull() || peer.isNull() || owner==peer) return "invalid_contact";
    const auto a=owner.toRfc4122(), b=peer.toRfc4122(), first=std::min(a,b), second=std::max(a,b);
    QSqlQuery query(db);
    if (action=="request") {
        if (!execute(query,R"sql(INSERT OR IGNORE INTO friendships(first,second,requester)
            SELECT ?,?,? WHERE EXISTS(SELECT 1 FROM accounts WHERE id=?)
            AND NOT EXISTS(SELECT 1 FROM blocks WHERE (owner=? AND peer=?) OR (owner=? AND peer=?))
            AND (SELECT COUNT(*) FROM friendships WHERE first=? OR second=?)<64
            AND (SELECT COUNT(*) FROM friendships WHERE first=? OR second=?)<64)sql",
            {first,second,a,b,a,b,b,a,a,a,b,b})) return "account_storage";
    } else if (action=="accept" || action=="reject") {
        const auto sql = action=="accept" ?
            "UPDATE friendships SET accepted=1 WHERE first=? AND second=? AND requester=? AND accepted=0" :
            "DELETE FROM friendships WHERE first=? AND second=? AND requester=? AND accepted=0";
        if (!execute(query,sql,{first,second,b})) return "account_storage";
    } else if (action=="remove") {
        if (!execute(query,"DELETE FROM friendships WHERE first=? AND second=?",{first,second})) return "account_storage";
    } else if (action=="unblock") {
        if (!execute(query,"DELETE FROM blocks WHERE owner=? AND peer=?",{a,b})) return "account_storage";
    } else if (action=="block") {
        if (!db.transaction()) return "account_storage";
        const bool inserted=execute(query,R"sql(INSERT OR IGNORE INTO blocks(owner,peer)
            SELECT ?,? WHERE EXISTS(SELECT 1 FROM accounts WHERE id=?)
            AND (SELECT COUNT(*) FROM blocks WHERE owner=?)<64)sql",{a,b,b,a});
        if (!inserted || !query.numRowsAffected()) {
            db.rollback();
            return inserted ? "contact_unavailable" : "account_storage";
        }
        if (!execute(query,"DELETE FROM friendships WHERE first=? AND second=?",{first,second}) || !db.commit()) {
            db.rollback();
            return "account_storage";
        }
        return {};
    } else return "invalid_contact";
    return query.numRowsAffected()==1 ? QString{} : QStringLiteral("contact_unavailable");
}
