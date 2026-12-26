#pragma once

#include <QDir>
#include <QLockFile>
#include <QSqlDatabase>
#include <QUuid>
#include <map>
#include <memory>

class QFile;

class BlobStore final {
public:
    static constexpr qint64 part = 24 * 1024;
    static constexpr qint64 lifetime = 7 * 24 * 3600;
    static constexpr qint64 timeout = 30 * 60;
    static constexpr qint64 budget = 512 * 1024 * 1024;
    static constexpr qint64 capacity = 8LL * 1024 * 1024 * 1024;
    struct Record {
        QUuid owner;
        qint64 size = 0;
        qint64 expiry = 0;
        QByteArray route;
    };

    explicit BlobStore(const QString &root);
    ~BlobStore();
    Q_DISABLE_COPY_MOVE(BlobStore)
    bool ready() const { return active; }
    QString begin(const QUuid &owner,const QUuid &id,qint64 size,const QByteArray &route,qint64 now,bool restart=false);
    QString append(const QUuid &owner,const QUuid &id,qint64 offset,QByteArrayView bytes);
    QString finish(const QUuid &owner,const QUuid &id,qint64 now);
    bool cancel(const QUuid &owner,const QUuid &id);
    Record pending(const QUuid &owner,const QUuid &id,qint64 now) const;
    Record lookup(const QUuid &id,qint64 now);
    QByteArray read(const QUuid &id,const Record &record,qint64 offset);
    bool sweep(qint64 now);

private:
    struct Upload {
        Record record;
        std::unique_ptr<QFile> file;
        qint64 deadline = 0;
    };

    QString path(const QUuid &id,bool incoming=false) const;
    Record stored(const QUuid &id);
    QDir folder;
    QLockFile lock;
    QSqlDatabase db;
    std::map<QUuid,Upload> uploads;
    bool active = false;
};
