#pragma once

#include <QJsonObject>
#include <QSqlDatabase>
#include <QUuid>

class Accounts final {
public:
    explicit Accounts(const QString &path);
    ~Accounts();
    Q_DISABLE_COPY_MOVE(Accounts)

    bool ready() const { return active; }
    QString enroll(const QUuid &id, int device, const QByteArray &key, const QString &user,
                   const QString &name, const QByteArray &password);
    QString login(const QUuid &id, int device, const QByteArray &key,
                  const QString &user, const QByteArray &password);
    QString change(const QUuid &id, const QByteArray &previous, const QByteArray &password);
    QJsonObject profile(const QUuid &id);

private:
    QSqlDatabase db;
    QByteArray dummy;
    bool active = false;
};
