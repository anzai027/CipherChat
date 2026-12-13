#pragma once
#include <QSqlDatabase>
#include <QUuid>

class Directory final {
public:
    explicit Directory(const QString &path);
    ~Directory();
    Q_DISABLE_COPY_MOVE(Directory)
    bool ready() const { return active; }
    bool bind(const QUuid &account, int device, const QByteArray &identity);
    bool contains(const QUuid &account,const QByteArray &key,const QByteArray &bundle);
    qint64 generation(const QUuid &account);
    int available(const QUuid &account);
    static qint64 slot(const QByteArray &key, const QByteArray &bundle);
    QString upload(const QUuid &account, const QByteArray &key, const QByteArray &bundle);
    struct Claim { QByteArray data; QString error; };
    Claim claim(const QUuid &owner, const QUuid &requester, const QUuid &request,
                const QByteArray &expected = {});
private:
    QSqlDatabase db;
    bool active = false;
};
