#pragma once

#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <memory>

class Messenger;

class BlobTransfer final : public QObject {
    Q_OBJECT
public:
    explicit BlobTransfer(Messenger &wire);
    ~BlobTransfer() override = default;
    bool upload(const QUuid &id,const QString &cipher,const QJsonArray &peers,const QJsonArray &group={},bool restart=false);
    bool download(const QUuid &id,qint64 size,const QString &staging);
    void cancel();
signals:
    void progress(qint64 bytes,qint64 total);
    void completed(QUuid id,QString error);
private:
    enum class Step { Idle, Begin, Chunk, Finish, Stat, Read, Cancel };
    bool request(Step next,QString type,QJsonObject fields={});
    void answer(const QString &type,const QJsonObject &fields);
    void next();
    void done(const QString &error={});
    Messenger &wire;
    std::unique_ptr<QFile> input;
    std::unique_ptr<QSaveFile> output;
    QUuid id;
    qint64 size=0,pos=0,sent=0;
    Step step=Step::Idle;
    bool cancelled=false;
};
