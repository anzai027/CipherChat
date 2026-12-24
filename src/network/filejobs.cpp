#include "messenger.h"
#include "attachment.h"
#include "blobtransfer.h"

#include <QDir>
#include <QRegularExpression>
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <QImageIOHandler>
#include <QDateTime>
#include <QMimeDatabase>
#include <QTemporaryDir>
#include "privacy.h"
#include <QScopeGuard>
#include <QThreadPool>
#include <atomic>
#include <utility>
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

}

bool Privacy::deliver(const QString &source,const QString &target,const std::atomic_bool &cancelled) {
    if (cancelled || QFileInfo::exists(target) || !parents(target) ||
        !parents(source) || !local(source,false)) return false;
    const auto from=QDir::toNativeSeparators(source).toStdWString();
    const auto to=QDir::toNativeSeparators(target).toStdWString();
    // 同卷直接移动认证文件，禁止覆盖或隐式跨卷复制。
    if (MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH)) return true;
    if (GetLastError()!=ERROR_NOT_SAME_DEVICE) return false;
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) return false;
    const auto name=QFileInfo(target).absolutePath()+"/.cipherchat-"+QUuid::createUuid().toString(QUuid::Id128);
    const auto path=QDir::toNativeSeparators(name).toStdWString();
    const auto handle=CreateFileW(path.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (handle==INVALID_HANDLE_VALUE) return false;
    const auto guard=qScopeGuard([&]{ CloseHandle(handle); });
    FILE_DISPOSITION_INFO disposition{TRUE};
    auto mark=[&](bool remove) {
        disposition.DeleteFile=remove;
        return SetFileInformationByHandle(handle,FileDispositionInfo,&disposition,sizeof(disposition));
    };
    if (!mark(true)) return false;
    qint64 left=input.size();
    while (left>0) {
        auto bytes=input.read(qMin<qint64>(left,Attachment::chunk));
        DWORD written=0;
        if (cancelled || bytes.isEmpty() || !WriteFile(handle,bytes.constData(),DWORD(bytes.size()),&written,nullptr)
            || written!=bytes.size()) return false;
        left-=written;
    }
    const auto length=to.size()*sizeof(wchar_t);
    QByteArray storage(sizeof(FILE_RENAME_INFO)+length,0);
    auto *info=reinterpret_cast<FILE_RENAME_INFO *>(storage.data());
    info->FileNameLength=DWORD(length);
    std::memcpy(info->FileName,to.data(),length);
    if (!FlushFileBuffers(handle) || !parents(target) || cancelled || !mark(false)) return false;
    if (SetFileInformationByHandle(handle,FileRenameInfo,info,DWORD(storage.size()))) return true;
    if (!mark(true)) qWarning("export_cleanup_failed");
    return false;
}

namespace {
QByteArray thumbnail(QFile &file,const QString &media,const QString &name) {
    const bool png=media=="image/png";
    const auto suffix=QFileInfo(name).suffix().toLower();
    if (png ? suffix!="png" : (media!="image/jpeg" || (suffix!="jpg" && suffix!="jpeg"))) return {};
    if (file.size()<12 || file.size()>8*1024*1024 || !file.seek(0)) return {};
    const auto head=file.peek(8);
    if (!file.seek(file.size()-(png ? 12 : 2))) return {};
    const auto tail=file.read(12);
    if (png) {
        if (head!=QByteArray::fromHex("89504e470d0a1a0a") || tail!=QByteArray::fromHex("0000000049454e44ae426082")) return {};
    } else if (!head.startsWith(QByteArray::fromHex("ffd8ff")) || tail!=QByteArray::fromHex("ffd9")) return {};
    if (!file.seek(0)) return {};
    QImageReader reader(&file,png ? "png" : "jpeg");
    reader.setAutoDetectImageFormat(false);
    const auto size=reader.size();
    if (size.isEmpty() || size.width()>4096 || size.height()>4096 || qint64(size.width())*size.height()>4194304) return {};
    reader.setAutoTransform(true);
    const bool turn=reader.transformation().testFlag(QImageIOHandler::TransformationRotate90);
    const auto box=turn ? QSize(156,248) : QSize(248,156);
    reader.setScaledSize(size.scaled(box,Qt::KeepAspectRatio));
    const auto image=reader.read();
    if (image.isNull() || image.width()>248 || image.height()>156) return {};
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer,"PNG") || buffer.size()>128*1024) return {};
    return buffer.data();
}
}

QByteArray Privacy::preview(const QString &path,const QString &media,const QString &name) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return thumbnail(file,media,name);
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
                if (!dir.remove(file)) qWarning("staging_cleanup_failed");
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
        QByteArray preview;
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
                const auto id=wire.sendGroup(job->room,body,{},&job->group->context);
                if (id.isEmpty()) return complete("group_unavailable");
                if (!job->preview.isEmpty()) emit wire.outgoingImage(job->room,id,job->preview);
            } else {
                if (wire.trust(job->room)!="verified" || wire.number(job->room)!=job->number)
                    return complete("blob_identity_changed");
                const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
                const auto &file=job->description;
                if (!job->preview.isEmpty()) emit wire.outgoingImage(job->room,id,job->preview);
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
            const bool opened=input.open(QIODevice::ReadOnly);
            const auto stamp=opened ? input.fileTime(QFileDevice::FileModificationTime) : QDateTime{};
            const auto result=opened ?
                Attachment::Codec::seal(input,file,item->description,item->key,
                    [&](qint64,qint64){ return !item->cancelled; }) : Attachment::Error::Read;
            // 仅从发件人已经选定并读完的同一个文件取图。
            if (result==Attachment::Error::Ok && !item->cancelled && stamp.isValid()) {
                const auto &photo=item->description;
                auto png=thumbnail(input,photo.media,photo.name);
                if (!png.isEmpty() && input.size()==photo.size && input.fileTime(QFileDevice::FileModificationTime)==stamp)
                    item->preview=std::move(png);
            }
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
            const auto image=result==Attachment::Error::Ok && !item->cancelled ?
                Privacy::preview(file,item->description.media,item->description.name) : QByteArray{};
            const auto exported=result==Attachment::Error::Ok && Privacy::deliver(file,item->target,item->cancelled);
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
