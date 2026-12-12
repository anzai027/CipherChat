#include "groups.h"
#include "engine.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <algorithm>
#include <limits>

namespace {
QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
QString hex(const QByteArray &bytes) { return QString::fromLatin1(bytes.toHex()); }

QJsonArray payload(const GroupEvent &event) {
    return {"cipherchat/group/event/1", token(event.group), event.epoch, hex(event.previous),
            event.actor.encode(), event.action, event.target.encode(), event.name, event.avatar};
}
QByteArray digest(const QJsonArray &row) {
    return QCryptographicHash::hash(QJsonDocument(row).toJson(QJsonDocument::Compact),
                                   QCryptographicHash::Sha256);
}
bool profile(const QString &name, const QString &avatar) {
    if (name.isEmpty() || name != name.trimmed() || name.toUtf8().size() > 96 ||
        avatar.toUtf8().size() > 24) return false;
    const auto visible = [](QChar unit) {
        return unit.category() != QChar::Other_Control && unit.category() != QChar::Other_Format &&
               unit.category() != QChar::Separator_Line && unit.category() != QChar::Separator_Paragraph;
    };
    return std::all_of(name.begin(), name.end(), visible) &&
           std::all_of(avatar.begin(), avatar.end(), visible);
}
}

bool GroupMember::valid() const {
    return !account.isNull() && device > 0 && device <= 127 && generation > 0 &&
           generation <= std::numeric_limits<int>::max() && key.size() == 33;
}
QJsonArray GroupMember::encode() const {
    if (account.isNull() && device == 0 && generation == 0 && key.isEmpty()) return {};
    return {token(account), device, generation, hex(key)};
}
std::optional<GroupMember> GroupMember::decode(const QJsonArray &row) {
    if (row.isEmpty()) return GroupMember{};
    if (row.size() != 4) return {};
    const GroupMember member{QUuid(row[0].toString()), row[1].toInt(), row[2].toInteger(),
                             QByteArray::fromHex(row[3].toString().toLatin1())};
    if (!member.valid() || member.encode() != row) return {};
    return member;
}

QByteArray GroupEvent::digest() const { return ::digest(payload(*this)); }
QByteArray GroupEvent::hash() const { return ::digest(encode()); }
QJsonArray GroupEvent::encode() const {
    auto row = payload(*this);
    row.append(hex(signature));
    return row;
}
std::optional<GroupEvent> GroupEvent::decode(const QJsonArray &row) {
    if (row.size() != 10 || !row[4].isArray() || !row[6].isArray()) return {};
    const auto actor = GroupMember::decode(row[4].toArray());
    const auto target = GroupMember::decode(row[6].toArray());
    if (!actor || !target) return {};
    const GroupEvent event{QUuid(row[1].toString()), row[2].toInteger(),
                          QByteArray::fromHex(row[3].toString().toLatin1()), *actor, row[5].toString(),
                          *target, row[7].toString(), row[8].toString(),
                          QByteArray::fromHex(row[9].toString().toLatin1())};
    if (event.encode() != row) return {};
    return event;
}

GroupState::Result GroupState::apply(const GroupEvent &event, const Pin &pin) {
    const auto &group = event.group;
    const auto &actor = event.actor;
    const auto &target = event.target;
    const auto &action = event.action;
    const bool vacant = target.encode().isEmpty();
    if (group.isNull() || (!id.isNull() && group != id) || event.epoch < 1 ||
        event.epoch > revisions || !actor.valid() || (!vacant && !target.valid()) ||
        action.size() > 12 || event.signature.size() != 64 ||
        event.previous.size() != (event.epoch == 1 ? 0 : 32)) return Result::Invalid;

    if (action == "create" || action == "edit") {
        if (!vacant || !profile(event.name, event.avatar)) return Result::Invalid;
    } else if (!event.name.isEmpty() || !event.avatar.isEmpty()) {
        return Result::Invalid;
    }

    const auto hash = event.hash();
    if (event.epoch <= epoch()) {
        return hashes.at(event.epoch - 1) == hash ? Result::Duplicate : Result::Conflict;
    }
    if (event.epoch != epoch() + 1) return Result::Gap;
    if (event.previous != head()) return Result::Conflict;
    if (dissolved) return Result::Forbidden;
    if (!CryptoEngine::verify(actor.key, event.digest(), event.signature)) return Result::Invalid;

    if (id.isNull()) {
        if (action != "create") return Result::Invalid;
        if (!pin || !pin(actor)) return Result::Untrusted;
        id = group;
        title = event.name;
        icon = event.avatar;
        people.insert(actor.account, {actor, Role::Owner});
    } else if (action == "accept" || action == "decline") {
        const auto invite = pending.constFind(actor.account);
        if (!vacant || invite == pending.cend() || *invite != actor) return Result::Forbidden;
        if (action == "accept") people.insert(actor.account, {actor, Role::Member});
        pending.remove(actor.account);
    } else {
        const auto author = people.constFind(actor.account);
        if (author == people.cend() || author->identity != actor) return Result::Forbidden;
        const bool owner = author->role == Role::Owner;
        const bool manager = author->role != Role::Member;
        auto peer = people.find(target.account);
        const bool bound = peer != people.end() && peer->identity == target;
        if (action == "invite") {
            if (!manager || vacant || bound || people.contains(target.account) ||
                pending.contains(target.account)) return Result::Forbidden;
            if (people.size() + pending.size() >= limit) return Result::Full;
            pending.insert(target.account, target);
        } else if (action == "cancel") {
            const auto invite = pending.constFind(target.account);
            if (!manager || invite == pending.cend() || *invite != target) return Result::Forbidden;
            pending.remove(target.account);
        } else if (action == "remove") {
            if (!manager || !bound || target.account == actor.account ||
                peer->role == Role::Owner || (!owner && peer->role == Role::Admin)) return Result::Forbidden;
            people.erase(peer);
        } else if (action == "leave") {
            if (!vacant || owner) return Result::Forbidden;
            people.remove(actor.account);
        } else if (action == "promote" || action == "demote" || action == "transfer") {
            if (!owner || !bound || target.account == actor.account) return Result::Forbidden;
            if (action == "promote" && peer->role == Role::Member) peer->role = Role::Admin;
            else if (action == "demote" && peer->role == Role::Admin) peer->role = Role::Member;
            else if (action == "transfer") {
                people[actor.account].role = Role::Member;
                people[target.account].role = Role::Owner;
            } else return Result::Forbidden;
        } else if (action == "replace") {
            if (!owner || peer == people.end() || target.generation != peer->identity.generation + 1 ||
                target.key == peer->identity.key) return Result::Forbidden;
            if (!pin || !pin(target)) return Result::Untrusted;
            peer->identity = target;
        } else if (action == "edit") {
            if (!manager) return Result::Forbidden;
            title = event.name;
            icon = event.avatar;
        } else if (action == "dissolve") {
            if (!owner || !vacant) return Result::Forbidden;
            dissolved = true;
            pending.clear();
            people.clear();
        } else {
            return Result::Invalid;
        }
    }
    hashes.append(hash);
    return Result::Applied;
}

QMap<QUuid, GroupMember> GroupState::members() const {
    QMap<QUuid, GroupMember> list;
    for (auto row = people.cbegin(); row != people.cend(); ++row) list.insert(row.key(), row->identity);
    return list;
}
std::optional<GroupState::Role> GroupState::role(const QUuid &account) const {
    const auto row = people.constFind(account);
    if (row == people.cend()) return {};
    return row->role;
}
