#pragma once

#include <QJsonArray>
#include <QMap>
#include <QUuid>
#include <functional>
#include <optional>

struct GroupMember {
    QUuid account;
    int device = 0;
    qint64 generation = 0;
    QByteArray key;

    bool valid() const;
    QJsonArray encode() const;
    static std::optional<GroupMember> decode(const QJsonArray &row);
    bool operator==(const GroupMember &) const = default;
};

struct GroupEvent {
    QUuid group;
    qint64 epoch = 0;
    QByteArray previous;
    GroupMember actor;
    QString action;
    GroupMember target;
    QString name, avatar;
    QByteArray signature;

    QByteArray digest() const;
    QByteArray hash() const;
    QJsonArray encode() const;
    static std::optional<GroupEvent> decode(const QJsonArray &row);
};

class GroupState final {
public:
    enum class Role { Member, Admin, Owner };
    enum class Result { Applied, Duplicate, Invalid, Gap, Conflict, Untrusted, Forbidden, Full };
    using Pin = std::function<bool(const GroupMember &)>;
    static constexpr int limit = 50;
    static constexpr int revisions = 4096;

    Result apply(const GroupEvent &event, const Pin &pin);
    QUuid group() const { return id; }
    qint64 epoch() const { return hashes.size(); }
    QByteArray head() const { return hashes.isEmpty() ? QByteArray{} : hashes.last(); }
    QString name() const { return title; }
    QString avatar() const { return icon; }
    bool closed() const { return dissolved; }
    bool contains(const QUuid &account) const { return people.contains(account); }
    QMap<QUuid, GroupMember> members() const;
    QMap<QUuid, GroupMember> invites() const { return pending; }
    std::optional<Role> role(const QUuid &account) const;

private:
    struct Entry { GroupMember identity; Role role; };
    QUuid id;
    QList<QByteArray> hashes;
    QMap<QUuid, Entry> people;
    QMap<QUuid, GroupMember> pending;
    QString title, icon;
    bool dissolved = false;
};
