#pragma once

#include "groups.h"
#include "device.h"

#include <QSqlDatabase>

class GroupLedger final {
public:
    explicit GroupLedger(const QString &path,int limit=20);
    ~GroupLedger();
    Q_DISABLE_COPY_MOVE(GroupLedger)
    bool ready() const { return active; }
    QString append(const GroupEvent &event, const GroupState::Pin &pin);
    struct Page { QJsonArray rows; qint64 upto = 0; QString error; };
    Page page(const GroupMember &member,const QUuid &group,qint64 after);
    Page list(const GroupMember &member);
    QString authorize(const Device::Group &group,const GroupMember &from,const GroupMember &to,
                      bool historical,bool receipt,const QSqlDatabase &source = {});
private:
    bool load(const QUuid &group,GroupState &state,const QSqlDatabase &source,
              const std::function<void(const GroupState &)> &visit = {});
    QSqlDatabase db;
    const int limit;
    bool active = false;
};
