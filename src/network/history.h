#pragma once

#include "vault.h"
#include "device.h"
#include "groups.h"
#include <QJsonArray>
#include <QSqlDatabase>
#include <QUuid>
#include <QVariantMap>

class History final {
public:
    History(const QString &path, const QUuid &owner);
    ~History();
    Q_DISABLE_COPY_MOVE(History)
    bool ready() const { return active; }
    bool put(const QString &peer,const QString &id,bool mine,const QString &text,const QString &reply={});
    QVariantMap page(const QString &peer,qint64 before,const QString &search={});
    QVariantMap reference(const QString &peer,const QString &id,bool group);
    bool erase(const QString &peer,const QString &id,const QString &author,bool group);
    bool clear(const QString &peer);
    bool seen(const QString &peer);
    QStringList unseen(const QString &peer);
    bool seen(const QString &peer,const QString &id);
    bool status(const QString &peer,const QString &id,int progress);
    bool settings(const QString &peer,bool pinned,bool muted);
    QVariantMap summary();
    bool cache(const QJsonArray &contacts);
    QJsonArray contacts();
    enum class Draft { Saved, Full, Failed };
    Draft groupCreate(const Device::Group &group,const QString &text,const QString &reply,const QJsonArray &targets);
    bool groupPut(const Device::Group &group,const QString &sender,const QString &id,const QString &text,
                  const QString &reply);
    bool groupProgress(const Device::Group &group,const QString &id,const QString &peer,int state);
    QJsonArray groupPending();
    QVariantMap groupPage(const QString &room,qint64 before,const QString &search={},const QString &sent={});
    QString attachment(const QString &room,const QString &id,bool group);
    bool groupOriginal(const Device::Group &group,const QString &id,const GroupMember &member);
    QJsonArray groupUnread(const QString &room);
    bool groupSeen(const QString &room,const QString &sender,const QString &delivery);
    bool groupSettings(const QString &room,bool pinned,bool muted);
    QVariantMap groupSummary();
    bool groupClear(const QString &room);
private:
    void previews(QVariantMap &rows,bool group);
    bool prepareGroups();
    bool groupScrub(const QString &room,const QString &message = {});
    QByteArray encrypt(const QByteArray &body,const QByteArray &context) const;
    QByteArray decrypt(const QByteArray &cipher,const QByteArray &context) const;
    QByteArray aad(const QString &peer,const QString &id,bool mine) const;
    const QUuid owner;
    Vault vault;
    QByteArray key;
    QSqlDatabase db;
    bool active = false;
};
