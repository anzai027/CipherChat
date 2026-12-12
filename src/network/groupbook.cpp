#include "groupbook.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace {
QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
}

GroupBook::GroupBook(const QString &path, const GroupMember &local) : local(local), vault(path) {
    if (!local.valid()) return;
    QByteArray bytes;
    const auto status = vault.load(bytes);
    if (status == Vault::Status::Missing) {
        active = true;
        return;
    }
    if (status != Vault::Status::Ok) return;
    const auto root = QJsonDocument::fromJson(bytes).object();
    const auto list = root.value("groups").toArray();
    if (root.size() != 3 || root.value("version") != 1 || root.value("local") != local.encode() ||
        !root.value("groups").isArray() || list.size() > limit) return;

    for (const auto &value : list) {
        const auto events = value.toArray();
        if (events.isEmpty() || events.size() > GroupState::revisions) return;
        Journal journal;
        for (const auto &row : events) {
            const auto event = GroupEvent::decode(row.toArray());
            if (!event || journal.state.apply(*event, [](const GroupMember &) { return true; }) !=
                          GroupState::Result::Applied) return;
        }
        const auto group = journal.state.group();
        if (groups.contains(group)) return;
        journal.events = events;
        groups.insert(group, journal);
    }
    active = true;
}

const GroupState *GroupBook::state(const QUuid &group) const {
    const auto row = groups.constFind(group);
    return active && row != groups.cend() ? &row->state : nullptr;
}

std::optional<GroupState> GroupBook::at(const QUuid &group,qint64 epoch,const QUuid &recipient) const {
    const auto row=groups.constFind(group);
    if (!active || row==groups.cend() || epoch<1 || epoch>row->events.size()) return {};
    if (epoch==row->state.epoch()) return row->state;
    GroupState version;
    std::optional<GroupState> result;
    const auto limit=recipient.isNull() ? epoch : row->events.size();
    GroupMember expected;
    for (qint64 i=0;i<limit;++i) {
        const auto event=GroupEvent::decode(row->events.at(i).toArray());
        if (!event || version.apply(*event,[](const GroupMember &) { return true; })!=GroupState::Result::Applied)
            return {};
        if (i+1==epoch) {
            result=version;
            expected=version.members().value(recipient);
        } else if (i+1>epoch && (!expected.valid() || version.members().value(recipient)!=expected)) return {};
    }
    return result;
}

QJsonArray GroupBook::rooms() const {
    QJsonArray list;
    if (!active) return list;
    for (auto row = groups.cbegin(); row != groups.cend(); ++row) {
        const auto &state = row->state;
        const auto members = state.members();
        const bool joined = members.value(local.account) == local;
        const bool invited = state.invites().value(local.account) == local;
        QJsonArray people;
        for (auto member = members.cbegin(); member != members.cend(); ++member) {
            const auto role = state.role(member.key());
            const QString name = role == GroupState::Role::Owner ? "owner" :
                                 role == GroupState::Role::Admin ? "admin" : "member";
            people.append(QJsonObject{{"account",token(member.key())},{"role",name}});
        }
        const auto last=GroupEvent::decode(row->events.last().toArray());
        QJsonArray offers;
        for (const auto &invite : state.invites()) offers.append(token(invite.account));
        list.append(QJsonObject{{"room",token(row.key())},{"epoch",state.epoch()},
            {"name",state.name()},{"avatar",state.avatar()},{"members",people},
            {"offers",offers},{"action",last ? last->action : QString{}},
            {"actor",last ? token(last->actor.account) : QString{}},
            {"target",last && last->target.valid() ? token(last->target.account) : QString{}},
            {"joined",joined},{"invited",invited},{"dissolved",state.closed()}});
    }
    return list;
}

GroupBook::Outcome GroupBook::receive(const QUuid &group, const QJsonArray &events,
                                     const GroupState::Pin &pin) {
    if (!active) return Outcome::Storage;
    if (group.isNull() || events.isEmpty() || events.size() > GroupState::revisions)
        return Outcome::Rejected;

    const bool known = groups.contains(group);
    if (!known && groups.size() >= limit) return Outcome::Rejected;
    auto journal = groups.value(group);
    bool changed = false;
    for (const auto &row : events) {
        const auto event = GroupEvent::decode(row.toArray());
        if (!event || event->group != group) return Outcome::Rejected;
        const auto result = journal.state.apply(*event, pin);
        if (result == GroupState::Result::Duplicate) continue;
        if (result != GroupState::Result::Applied) return Outcome::Rejected;
        journal.events.append(row);
        changed = true;
    }
    if (!changed) return Outcome::Duplicate;
    if (!known && journal.state.members().value(local.account) != local &&
                  journal.state.invites().value(local.account) != local) return Outcome::Rejected;

    QJsonArray list;
    for (auto row = groups.cbegin(); row != groups.cend(); ++row) {
        if (row.key() != group) list.append(row->events);
    }
    list.append(journal.events);
    const QJsonObject root{{"version",1},{"local",local.encode()},{"groups",list}};
    if (vault.save(QJsonDocument(root).toJson(QJsonDocument::Compact)) != Vault::Status::Ok) {
        active = false;
        return Outcome::Storage;
    }
    groups.insert(group, journal);
    return Outcome::Saved;
}
