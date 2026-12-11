#pragma once

#include <QSqlDatabase>
#include <QUuid>
#include <QList>

class Spool final {
public:
    struct Envelope { QUuid from, id; QByteArray cipher; };
    struct State { QString value, error; };
    explicit Spool(const QString &path);
    ~Spool();
    Q_DISABLE_COPY_MOVE(Spool)
    static constexpr int capacity = 256;
    static constexpr int lifetime = 7 * 24 * 60 * 60;
    bool ready() const { return active; }
    QString save(const QUuid &from, const QUuid &to, const QUuid &id, const QByteArray &cipher, qint64 now);
    QList<Envelope> fetch(const QUuid &to, qint64 now);
    bool consume(const QUuid &to, const QUuid &from, const QUuid &id);
    bool expire(qint64 now);
    State status(const QUuid &from,const QUuid &to,const QUuid &id);
private:
    bool sweep(qint64 now);
    QSqlDatabase db;
    bool active = false;
};
