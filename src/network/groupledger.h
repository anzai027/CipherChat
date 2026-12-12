#pragma once

#include "groups.h"

#include <QSqlDatabase>

class GroupLedger final {
public:
    explicit GroupLedger(const QString &path);
    ~GroupLedger();
    Q_DISABLE_COPY_MOVE(GroupLedger)
    bool ready() const { return active; }
    QString append(const GroupEvent &event, const GroupState::Pin &pin);
    struct Page { QJsonArray rows; qint64 upto = 0; QString error; };
    Page page(const GroupMember &member,const QUuid &group,qint64 after);
    Page list(const GroupMember &member);
private:
    bool load(const QUuid &group,GroupState &state);
    QSqlDatabase db;
    bool active = false;
};
