#pragma once

#include "groups.h"
#include "vault.h"

class GroupBook final {
public:
    enum class Outcome { Saved, Duplicate, Rejected, Storage };
    explicit GroupBook(const QString &path, const GroupMember &local);
    bool ready() const { return active; }
    const GroupState *state(const QUuid &group) const;
    std::optional<GroupState> at(const QUuid &group,qint64 epoch,const QUuid &recipient={}) const;
    QJsonArray rooms() const;
    Outcome receive(const QUuid &group, const QJsonArray &events, const GroupState::Pin &pin);
private:
    struct Journal { GroupState state; QJsonArray events; };
    static constexpr int limit = 128;
    GroupMember local;
    Vault vault;
    QMap<QUuid, Journal> groups;
    bool active = false;
};
