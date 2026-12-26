#pragma once

#include <QJsonObject>
#include <QJsonArray>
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
    QString update(const QUuid &id, const QString &name, const QString &avatar, const QString &bio);
    QJsonObject search(const QUuid &owner, const QString &user);
    QJsonObject relations(const QUuid &owner);
    QString relate(const QUuid &owner, const QUuid &peer, const QString &action);
    bool friends(const QUuid &owner, const QUuid &peer);
    QByteArray session(const QUuid &id);
    bool resume(const QUuid &id,int device,const QByteArray &key,const QByteArray &secret);
    bool revoke(const QUuid &id);
    QByteArray recovery(const QString &user);
    QUuid recoveryAccount(const QString &user,const QByteArray &password,const QByteArray &code);
    QString replace(const QUuid &id,int device,const QByteArray &key,const QByteArray &code,
                    const QList<QByteArray> &bundles);

private:
    friend class SecureRouter;
    QByteArray credential(const QString &user);
    static QByteArray compute(const QByteArray &digest,QByteArray password,bool create);
    QString finish(const QUuid &id,int device,const QByteArray &key,const QString &user,
                   const QString &name,const QByteArray &digest,bool create);
    bool createRelations();
    bool createSessions();
    QSqlDatabase db;
    QByteArray dummy;
    bool active = false;
};
