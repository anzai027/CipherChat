#include "messenger.h"
#include "attachment.h"
#include "blobtransfer.h"

#include <QDir>
#include <QRegularExpression>
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QThreadPool>
#include <atomic>
#include <windows.h>

namespace {
bool local(const QString &path,bool directory) {
    const auto name=QDir::toNativeSeparators(path);
    const auto attrs=GetFileAttributesW(reinterpret_cast<LPCWSTR>(name.utf16()));
    return attrs!=INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(attrs & FILE_ATTRIBUTE_DIRECTORY)==directory;
}

bool parents(QString path) {
    QDir dir(QFileInfo(path).absolutePath());
    do {
        if (!local(dir.absolutePath(),true)) return false;
        if (dir.isRoot()) return true;
    } while (dir.cdUp());
    return false;
}

bool exportFile(const QString &source,const QString &target,const std::atomic_bool &cancelled) {
    if (QFileInfo::exists(target) || !parents(target)) return false;
    QFile input(source);
    QTemporaryFile file(QFileInfo(target).absolutePath()+"/.cipherchat-XXXXXX");
    if (!input.open(QIODevice::ReadOnly) || !file.open()) return false;
    while (!input.atEnd()) {
        auto bytes=input.read(Attachment::chunk);
        if (cancelled || bytes.isEmpty() || file.write(bytes)!=bytes.size()) return false;
    }
    if (!file.flush()) return false;
    file.close();
    if (cancelled || !parents(target)) return false;
    if (!file.rename(target)) return false;
    file.setAutoRemove(false);
    return true;
}

QByteArray preview(const QString &path,const QString &media) {
    const QByteArray format=media=="image/png" ? QByteArray("png") :
                            media=="image/jpeg" ? QByteArray("jpeg") : QByteArray{};
    if (format.isEmpty()) return {};
    QImageReader reader(path,format);
    reader.setAutoDetectImageFormat(false);
    const auto size=reader.size();
    if (!size.isValid() || size.width()>4096 || size.height()>4096) return {};
    reader.setScaledSize(size.scaled(248,156,Qt::KeepAspectRatio));
    const auto image=reader.read();
    if (image.isNull() || image.width()>248 || image.height()>156) return {};
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer,"PNG") || buffer.size()>128*1024) return {};
    return buffer.data();
}
}

void Messenger::cleanupFiles() {
    // 仅在持有设备和历史锁时清理上次异常退出的工作文件。
    QDir root(historyPath+".files");
    if (!local(root.absolutePath(),true) || !parents(root.absolutePath())) return;
    static const QRegularExpression job("^job-[a-zA-Z0-9]{6}$");
    static const QRegularExpression output("^(verified|sealed)([.][a-zA-Z0-9]{6})?$");
    for (const auto &name : root.entryList({"job-*"},QDir::Dirs|QDir::NoSymLinks)) {
        QDir dir(root.filePath(name));
        if (!job.match(name).hasMatch() || !local(dir.absolutePath(),true)) continue;
        for (const auto &file : dir.entryList(QDir::Files|QDir::Hidden|QDir::NoSymLinks)) {
            if (output.match(file).hasMatch() && local(dir.filePath(file),false) && parents(dir.filePath(file)))
                dir.remove(file);
        }
        root.rmdir(name);
    }
}

struct Messenger::Files {
    struct Job {
        explicit Job(const QString &root) : folder(QDir(root).filePath("job-XXXXXX")) {}
        QTemporaryDir folder;
        Attachment::Description description;
        Attachment::Key key;
        QString room,number,target;
        std::optional<BlobGroup> group;
        std::atomic_bool cancelled=false;
    };

    explicit Files(Messenger &messenger) : wire(messenger),transfer(messenger) {
        pool.setMaxThreadCount(1);
        QObject::connect(&transfer,&BlobTransfer::completed,&wire,[this](const QUuid &,const QString &error){
            if (!job) return;
            if (!job->cancelled && (error=="blob_disconnected" || error=="blob_timeout")) {
                paused=true;
                emit wire.fileComplete("retry",error);
                return;
            }
            if (!error.isEmpty()) return complete(error);
            if (!job->target.isEmpty()) return decrypt(job);
            if (job->cancelled || !wire.blobsReady) return complete("blob_cancelled");
            const auto body=Attachment::envelope(job->description,job->key);
            if (body.isEmpty()) return complete("blob_invalid");
            if (job->group) {
                if (wire.sendGroup(job->room,body,{},&job->group->context).isEmpty())
                    return complete("group_unavailable");
            } else {
                if (wire.trust(job->room)!="verified" || wire.number(job->room)!=job->number)
                    return complete("blob_identity_changed");
                const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
                const auto &file=job->description;
                emit wire.fileQueued(job->room,id,file.name,file.media,file.size);
                wire.send(job->room,body,id);
            }
            complete({}, "envelope_attempted");
        });
        QObject::connect(&transfer,&BlobTransfer::progress,&wire,[this](qint64 bytes,qint64 total){
            if (job) emit wire.fileProgress(job->target.isEmpty() ? "upload" : "download",bytes,total);
        });
    }

    ~Files() {
        if (job) job->cancelled=true;
        pool.waitForDone();
    }

    std::shared_ptr<Job> begin() {
        if (job || wire.historyPath.isEmpty() || !wire.blobsReady || !wire.history || !wire.history->ready()) return {};
        const auto root=wire.historyPath+".files";
        if (!QDir().mkpath(root) || !local(root,true) || !parents(root)) return {};
        auto item=std::make_shared<Job>(root);
        return item->folder.isValid() ? item : nullptr;
    }

    void complete(const QString &error,const QString &stage={}) {
        job.reset();
        paused=false;
        emit wire.fileComplete(stage,error);
    }

    bool start(const Job &item,bool restart=false) {
        const auto file=item.folder.filePath("sealed");
        if (!item.target.isEmpty()) return transfer.download(item.description.blob,
            Attachment::Codec::sealedSize(item.description.size),file);
        if (item.group) {
            const auto current=wire.groupAttachment(item.room);
            if (!current || current->context.epoch!=item.group->context.epoch ||
                current->context.head!=item.group->context.head || current->peers!=item.group->peers) return false;
        } else if (wire.trust(item.room)!="verified" || wire.number(item.room)!=item.number) return false;
        const auto peers=item.group ? item.group->peers : QJsonArray{item.room};
        const auto context=item.group ? item.group->context.encode() : QJsonArray{};
        return transfer.upload(item.description.blob,file,peers,context,restart);
    }

    void encrypt(const std::shared_ptr<Job> &item,const QString &source) {
        pool.start([this,item,source]{
            QFile input(source);
            const auto file=item->folder.filePath("sealed");
            const auto result=input.open(QIODevice::ReadOnly) ?
                Attachment::Codec::seal(input,file,item->description,item->key,
                    [&](qint64,qint64){ return !item->cancelled; }) : Attachment::Error::Read;
            QMetaObject::invokeMethod(&wire,[this,item,result]{
                if (job!=item) return;
                if (item->cancelled) return complete("blob_cancelled");
                if (result!=Attachment::Error::Ok) return complete("blob_encrypt");
                if (!start(*item)) complete("blob_unavailable");
            });
        });
    }

    void decrypt(const std::shared_ptr<Job> &item) {
        emit wire.fileProgress("authenticate",0,item->description.size);
        pool.start([this,item]{
            QFile input(item->folder.filePath("sealed"));
            const auto file=item->folder.filePath("verified");
            const auto result=input.open(QIODevice::ReadOnly) ?
                Attachment::Codec::open(input,file,item->description,item->key,
                    [&](qint64,qint64){ return !item->cancelled; }) : Attachment::Error::Read;
            const auto exported=result==Attachment::Error::Ok && exportFile(file,item->target,item->cancelled);
            const auto image=exported && !item->cancelled ? preview(file,item->description.media) : QByteArray{};
            QMetaObject::invokeMethod(&wire,[this,item,result,exported,image]{
                if (job!=item) return;
                if (!exported && item->cancelled) return complete("blob_cancelled");
                if (result!=Attachment::Error::Ok) return complete("blob_authentication");
                if (!exported) return complete("blob_export");
                if (!image.isEmpty()) emit wire.filePreview(image);
                complete({},"authenticated");
            });
        });
    }

    Messenger &wire;
    BlobTransfer transfer;
    QThreadPool pool;
    std::shared_ptr<Job> job;
    bool paused=false;
};

bool Messenger::sendFile(const QString &room,bool group,const QString &source) {
    if (!files) files=std::make_shared<Files>(*this);
    const auto item=files->begin();
    const QFileInfo file(source);
    if (!item || !file.isFile() || !local(file.absoluteFilePath(),false) || !parents(file.absoluteFilePath())) return false;
    item->room=room;
    item->description={QUuid::createUuid(),QUuid::createUuid(),file.size(),file.fileName(),
        QMimeDatabase().mimeTypeForFile(file,QMimeDatabase::MatchExtension).name()};
    if (!item->description.valid()) return false;
    if (group) {
        item->group=groupAttachment(room);
        if (!item->group) return false;
    } else {
        if (trust(room)!="verified") return false;
        item->number=number(room);
    }
    files->job=item;
    emit fileProgress("encrypt",0,file.size());
    files->encrypt(item,file.absoluteFilePath());
    return true;
}

bool Messenger::saveFile(const QString &room,bool group,const QString &message,const QString &target) {
    if (!files) files=std::make_shared<Files>(*this);
    const auto item=files->begin();
    const QFileInfo file(target);
    if (!item || target.isEmpty() || file.exists() || !parents(file.absoluteFilePath()) ||
        !Attachment::inspect(history->attachment(room,message,group),item->description,&item->key)) return false;
    auto name=item->description;
    name.name=file.fileName();
    if (!name.valid()) return false;
    item->target=file.absoluteFilePath();
    const auto blob=item->description.blob;
    if (!files->transfer.download(blob,Attachment::Codec::sealedSize(item->description.size),
                                  item->folder.filePath("sealed"))) return false;
    files->job=item;
    emit fileProgress("download",0,Attachment::Codec::sealedSize(item->description.size));
    return true;
}

void Messenger::cancelFile() {
    if (!files || !files->job) return;
    files->job->cancelled=true;
    if (files->paused) files->complete("blob_cancelled");
    else files->transfer.cancel();
}

bool Messenger::retryFile() {
    if (!files || !files->paused || !files->job || !blobsReady || !files->start(*files->job,true)) return false;
    files->paused=false;
    const auto &job=*files->job;
    emit fileProgress(job.target.isEmpty() ? "upload" : "download",0,Attachment::Codec::sealedSize(job.description.size));
    return true;
}
