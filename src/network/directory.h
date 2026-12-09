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
    int available(const QUuid &account);
    bool upload(const QUuid &account, const QByteArray &bundle);
    QByteArray claim(const QUuid &owner, const QUuid &requester, const QUuid &request);
private:
    QSqlDatabase db;
    bool active = false;
};
