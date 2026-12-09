#pragma once

#include "vault.h"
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
    bool clear(const QString &peer);
    bool seen(const QString &peer);
    bool status(const QString &peer,const QString &id,int progress);
    bool settings(const QString &peer,bool pinned,bool muted);
    QVariantMap summary();
private:
    QByteArray encrypt(const QByteArray &body,const QByteArray &context) const;
    QByteArray decrypt(const QByteArray &cipher,const QByteArray &context) const;
    QByteArray aad(const QString &peer,const QString &id,bool mine) const;
    const QUuid owner;
    Vault vault;
    QByteArray key;
    QSqlDatabase db;
    bool active = false;
};
