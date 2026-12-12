#include "groupledger.h"
#include "spool.h"

#include <QJsonDocument>
#include <QDateTime>
#include <QScopeGuard>
#include <QSqlQuery>
#include <QSqlError>

namespace {
QByteArray encode(const QJsonArray &row) { return QJsonDocument(row).toJson(QJsonDocument::Compact); }
QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }

QMap<QUuid,GroupMember> audience(const GroupState &state) {
    auto result = state.members();
    const auto invites = state.invites();
    for (auto row = invites.cbegin(); row != invites.cend(); ++row) result.insert(row.key(), row.value());
    return result;
}

QString reason(GroupState::Result result) {
    using Status = GroupState::Result;
    switch (result) {
    case Status::Applied:
    case Status::Duplicate: return {};
    case Status::Forbidden:
    case Status::Untrusted: return "group_forbidden";
    case Status::Conflict:
    case Status::Gap: return "group_epoch_mismatch";
    case Status::Full: return "group_capacity";
    case Status::Invalid: return "invalid_group_event";
    }
    return "invalid_group_event";
}
}

GroupLedger::GroupLedger(const QString &path,int limit)
    : db(QSqlDatabase::addDatabase("QSQLITE",QUuid::createUuid().toString())),
      limit(std::clamp(limit,3,GroupState::limit)) {
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1000");
    if (!db.open()) return;
    QSqlQuery query(db);
    active = query.exec("PRAGMA synchronous=FULL") &&
        query.exec(R"sql(CREATE TABLE IF NOT EXISTS group_event(
            room TEXT NOT NULL, epoch INTEGER NOT NULL CHECK(epoch BETWEEN 1 AND 4096),
            event BLOB NOT NULL, PRIMARY KEY(room,epoch)
        ))sql") &&
        query.exec(R"sql(CREATE TABLE IF NOT EXISTS group_audience(
            room TEXT NOT NULL, account TEXT NOT NULL, binding BLOB NOT NULL,
            until INTEGER NOT NULL, PRIMARY KEY(room,account)
        ))sql") &&
        query.exec("CREATE INDEX IF NOT EXISTS group_audience_account ON group_audience(account,until,room)");
}
GroupLedger::~GroupLedger() {
    const auto name = db.connectionName();
    db.close();
    db = {};
    QSqlDatabase::removeDatabase(name);
}

bool GroupLedger::load(const QUuid &group,GroupState &state,const QSqlDatabase &source,
                       const std::function<void(const GroupState &)> &visit) {
    QSqlQuery query(source);
    query.prepare("SELECT epoch,event FROM group_event WHERE room=? ORDER BY epoch");
    query.addBindValue(token(group));
    if (!query.exec()) return false;
    while (query.next()) {
        const auto row = QJsonDocument::fromJson(query.value(1).toByteArray()).array();
        const auto event = GroupEvent::decode(row);
        if (!event || event->group != group || event->epoch != query.value(0).toLongLong() ||
            state.apply(*event,[](const GroupMember &) { return true; }) != GroupState::Result::Applied)
            return false;
        if (visit) visit(state);
    }
    return !query.lastError().isValid();
}

QString GroupLedger::authorize(const Device::Group &group,const GroupMember &from,const GroupMember &to,
                               bool historical,bool receipt,const QSqlDatabase &source) {
    if (!active) return "group_storage";
    if (!group.valid() || !from.valid() || !to.valid() || from.account==to.account) return "group_forbidden";
    GroupState state;
    bool permitted=false;
    const auto visit=[&](const GroupState &version) {
        if (version.epoch()<group.epoch) return;
        const auto people=version.members();
        if (version.epoch()==group.epoch)
            permitted=group.head==version.head() && people.value(from.account)==from && people.value(to.account)==to;
        else if (people.value(to.account)!=to || people.value(from.account)!=from)
            permitted=false;
    };
    if (!load(group.room,state,source.isValid() ? source : db,visit)) return "group_storage";
    if (!state.contains(to.account) || (!historical && !state.contains(from.account))) return "group_forbidden";
    if (!historical && !receipt && state.epoch()!=group.epoch) return "group_epoch_mismatch";
    return permitted ? QString{} : QStringLiteral("group_forbidden");
}

QString GroupLedger::append(const GroupEvent &event,const GroupState::Pin &pin) {
    if (!active) return "group_storage";
    QSqlQuery query(db);
    if (!query.exec("BEGIN IMMEDIATE")) return "group_storage";
    auto rollback = qScopeGuard([&] { QSqlQuery(db).exec("ROLLBACK"); });
    GroupState state;
    if (!load(event.group,state,db)) return "group_storage";
    const auto before = audience(state);
    const auto members = state.members();
    const auto result = state.apply(event,pin);
    if (result != GroupState::Result::Applied) return reason(result);
    const auto after = audience(state);
    if (event.action=="invite" && after.size()>std::max<qsizetype>(limit,before.size())) return "group_capacity";
    const auto room = token(event.group);
    query.prepare("INSERT INTO group_event(room,epoch,event) VALUES(?,?,?)");
    query.addBindValue(room);
    query.addBindValue(event.epoch);
    query.addBindValue(encode(event.encode()));
    if (!query.exec()) return "group_storage";

    for (auto row = before.cbegin(); row != before.cend(); ++row) {
        if (after.contains(row.key())) continue;
        query.prepare("UPDATE group_audience SET until=? WHERE room=? AND account=? AND until=0");
        query.addBindValue(event.epoch);
        query.addBindValue(room);
        query.addBindValue(token(row.key()));
        if (!query.exec() || query.numRowsAffected() != 1) return "group_storage";
    }
    for (auto row = after.cbegin(); row != after.cend(); ++row) {
        if (before.value(row.key()) == row.value()) continue;
        if (!before.contains(row.key())) {
            query.prepare("SELECT COUNT(*) FROM group_audience WHERE account=? AND until=0");
            query.addBindValue(token(row.key()));
            if (!query.exec() || !query.next()) return "group_storage";
            if (query.value(0).toInt() >= 128) return "group_capacity";
            query.finish();
        }
        query.prepare("INSERT INTO group_audience(room,account,binding,until) VALUES(?,?,?,0)"
                      " ON CONFLICT(room,account) DO UPDATE SET binding=excluded.binding, until=0");
        query.addBindValue(room);
        query.addBindValue(token(row.key()));
        query.addBindValue(encode(row.value().encode()));
        if (!query.exec()) return "group_storage";
    }
    const auto current=state.members();
    for (auto row=members.cbegin(); row!=members.cend(); ++row) {
        if (current.value(row.key())==row.value()) continue;
        if (!query.exec("SELECT 1 FROM pragma_table_info('envelopes') WHERE name='route'")) return "group_storage";
        const bool queue=query.next();
        if (!queue && query.lastError().isValid()) return "group_storage";
        query.finish();
        if (!queue) break;
        const auto id=row.key().toRfc4122();
        query.prepare(R"sql(UPDATE envelopes SET cipher=NULL,terminal=3,expiry=?
            WHERE cipher IS NOT NULL AND (sender=? OR recipient=?) AND length(route)>0
            AND json_extract(CAST(route AS TEXT),'$.group[1]')=?)sql");
        const auto expiry=QDateTime::currentSecsSinceEpoch()+Spool::lifetime;
        for (const auto &value : QList<QVariant>{expiry,id,id,room}) query.addBindValue(value);
        if (!query.exec()) return "group_storage";
    }
    if (!query.exec("COMMIT")) return "group_storage";
    rollback.dismiss();
    return {};
}

GroupLedger::Page GroupLedger::page(const GroupMember &member,const QUuid &group,qint64 after) {
    if (!active) return {{},0,"group_storage"};
    if (!member.valid() || group.isNull() || after < 0 || after > GroupState::revisions)
        return {{},0,"invalid_group_request"};
    QSqlQuery query(db);
    query.prepare("SELECT a.until,(SELECT MAX(e.epoch) FROM group_event e WHERE e.room=a.room)"
                  " FROM group_audience a WHERE a.room=? AND a.account=? AND a.binding=?");
    query.addBindValue(token(group));
    query.addBindValue(token(member.account));
    query.addBindValue(encode(member.encode()));
    if (!query.exec()) return {{},0,"group_storage"};
    if (!query.next()) return {{},0,query.lastError().isValid() ? "group_storage" : "group_forbidden"};
    const auto until = query.value(0).toLongLong(), head = query.value(1).toLongLong();
    const auto horizon = until > 0 ? until : head;
    query.finish();
    query.prepare("SELECT epoch,event FROM group_event WHERE room=? AND epoch>? AND epoch<=? ORDER BY epoch LIMIT 32");
    query.addBindValue(token(group));
    query.addBindValue(after);
    query.addBindValue(horizon);
    if (!query.exec()) return {{},0,"group_storage"};
    QJsonArray events;
    while (query.next()) {
        const auto row = QJsonDocument::fromJson(query.value(1).toByteArray()).array();
        if (query.value(0).toLongLong() != after + events.size() + 1 || row.isEmpty())
            return {{},0,"group_storage"};
        events.append(row);
    }
    if (query.lastError().isValid() || (after < horizon && events.isEmpty())) return {{},0,"group_storage"};
    return {events,horizon,{}};
}

GroupLedger::Page GroupLedger::list(const GroupMember &member) {
    if (!active) return {{},0,"group_storage"};
    if (!member.valid()) return {{},0,"invalid_group_request"};
    QSqlQuery query(db);
    query.prepare("SELECT room FROM group_audience WHERE account=? AND binding=? AND until=0 ORDER BY room LIMIT 129");
    query.addBindValue(token(member.account));
    query.addBindValue(encode(member.encode()));
    if (!query.exec()) return {{},0,"group_storage"};
    QJsonArray rooms;
    while (query.next()) rooms.append(query.value(0).toString());
    if (query.lastError().isValid() || rooms.size() > 128) return {{},0,"group_storage"};
    return {rooms,0,{}};
}
