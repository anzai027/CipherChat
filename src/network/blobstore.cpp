#include "blobstore.h"
#include "attachment.h"

#include <QFile>
#include <QFileInfo>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#endif

namespace {
bool ordinary(const QString &path,bool directory=false) {
#ifdef Q_OS_WIN
    const auto name=QDir::toNativeSeparators(path);
    const auto attrs=GetFileAttributesW(reinterpret_cast<LPCWSTR>(name.utf16()));
    return attrs!=INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT) &&
        bool(attrs & FILE_ATTRIBUTE_DIRECTORY)==directory;
#else
    struct stat info{};
    return lstat(QFile::encodeName(path).constData(),&info)==0 &&
           (directory ? S_ISDIR(info.st_mode) : S_ISREG(info.st_mode));
#endif
}

bool syncFile(QFile &file) {
    if (!file.flush()) return false;
#ifdef Q_OS_WIN
    return FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(file.handle())));
#else
    return fsync(file.handle())==0;
#endif
}

bool publish(const QString &source,const QString &target) {
    if (!ordinary(source)) return false;
#ifdef Q_OS_WIN
    return MoveFileExW(reinterpret_cast<LPCWSTR>(source.utf16()),
                       reinterpret_cast<LPCWSTR>(target.utf16()),MOVEFILE_WRITE_THROUGH);
#elif defined(Q_OS_IOS) || (defined(Q_OS_MACOS) && defined(CIPHERCHAT_LOOPBACK_TEST))
    // 苹果临时测试服务只发布已同步的密文，目标已存在时拒绝覆盖。
    if (::link(QFile::encodeName(source).constData(),QFile::encodeName(target).constData())!=0) return false;
    return QFile::remove(source);
#else
    // 同目录改名不得覆盖已有密文，目录写盘后才提交索引。
    const auto parent=QFile::encodeName(QFileInfo(source).absolutePath());
    const int fd=open(parent.constData(),O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return false;
    const bool ok=renameat2(AT_FDCWD,QFile::encodeName(source).constData(),
                            AT_FDCWD,QFile::encodeName(target).constData(),RENAME_NOREPLACE)==0 &&
                  fsync(fd)==0;
    close(fd);
    return ok;
#endif
}
}

BlobStore::BlobStore(const QString &root)
    : folder(QDir(root).absoluteFilePath("attachments")),lock(folder.filePath(".owner.lock")) {
    if (!QDir().mkpath(folder.absolutePath()) || !ordinary(folder.absolutePath(),true) ||
        QFileInfo(folder.filePath(".owner.lock")).isSymLink() || !lock.tryLock(0)) return;
    const auto file=folder.filePath("index.sqlite");
    if (QFileInfo(file).isSymLink() || (QFileInfo::exists(file) && !ordinary(file))) return;
    db=QSqlDatabase::addDatabase("QSQLITE",QUuid::createUuid().toString());
    db.setDatabaseName(file);
    if (!db.open()) return;
    QSqlQuery query(db);
    active=query.exec("PRAGMA synchronous=FULL") && query.exec(R"sql(
        CREATE TABLE IF NOT EXISTS objects(id BLOB PRIMARY KEY, owner BLOB NOT NULL, bytes INTEGER NOT NULL,
             expiry INTEGER NOT NULL, route BLOB NOT NULL))sql") &&
        query.exec("CREATE INDEX IF NOT EXISTS attachment_expiry ON objects(expiry)");
    if (!active) return;
    for (const auto &name : folder.entryList({"*.blob","*.part"},QDir::Files|QDir::Hidden)) {
        const QUuid id(name.chopped(5));
        if (id.isNull() || id.toString(QUuid::WithoutBraces)!=name.chopped(5)) continue;
        if (name.endsWith(".blob")) {
            query.prepare("SELECT 1 FROM objects WHERE id=?");
            query.addBindValue(id.toRfc4122());
            if (!query.exec()) { active=false; return; }
            if (query.next()) continue;
        }
        if (!QFile::remove(folder.filePath(name))) { active=false; return; }
    }
}

BlobStore::~BlobStore() {
    while (!uploads.empty())
        cancel(uploads.begin()->second.record.owner,uploads.begin()->first);
    if (db.isValid()) {
        const auto name=db.connectionName();
        db.close();
        db={};
        QSqlDatabase::removeDatabase(name);
    }
}

QString BlobStore::path(const QUuid &id,bool incoming) const {
    return folder.filePath(id.toString(QUuid::WithoutBraces)+(incoming ? ".part" : ".blob"));
}

BlobStore::Record BlobStore::stored(const QUuid &id) {
    QSqlQuery query(db);
    query.prepare("SELECT owner,bytes,expiry,route FROM objects WHERE id=?");
    query.addBindValue(id.toRfc4122());
    if (!active || !query.exec() || !query.next()) return {};
    return {QUuid::fromRfc4122(query.value(0).toByteArray()),query.value(1).toLongLong(),
            query.value(2).toLongLong(),query.value(3).toByteArray()};
}

BlobStore::Record BlobStore::lookup(const QUuid &id,qint64 now) {
    const auto record=stored(id);
    if (record.expiry<=now || !ordinary(path(id)) || QFileInfo(path(id)).size()!=record.size) return {};
    return record;
}

QString BlobStore::begin(const QUuid &owner,const QUuid &id,qint64 size,const QByteArray &route,qint64 now,bool restart) {
    if (!active) return "blob_storage";
    if (owner.isNull() || id.isNull() || size<Attachment::Codec::sealedSize(0) ||
        size>Attachment::Codec::sealedSize(Attachment::limit) || route.isEmpty() || route.size()>16384)
        return "blob_invalid";
    if (QFileInfo::exists(path(id))) return "blob_conflict";
    if (const auto found=uploads.find(id); found!=uploads.end()) {
        const auto &record=found->second.record;
        if (!restart || record.owner!=owner || record.size!=size || record.route!=route) return "blob_conflict";
        if (!cancel(owner,id)) return "blob_storage";
    }
    QSqlQuery query(db);
    query.prepare("SELECT coalesce(sum(bytes),0),coalesce(sum(CASE WHEN owner=? THEN bytes END),0),"
                  "count(*) FROM objects WHERE id<>?");
    query.addBindValue(owner.toRfc4122());
    query.addBindValue(id.toRfc4122());
    if (!query.exec() || !query.next()) return "blob_storage";
    auto global=query.value(0).toLongLong(), local=query.value(1).toLongLong();
    const auto count=query.value(2).toLongLong();
    query.finish();
    query.prepare("SELECT 1 FROM objects WHERE id=?");
    query.addBindValue(id.toRfc4122());
    if (!query.exec()) return "blob_storage";
    if (query.next()) return "blob_conflict";
    if (query.lastError().isValid()) return "blob_storage";
    int concurrent=0;
    for (const auto &[id,item] : uploads) {
        global+=item.record.size;
        if (item.record.owner==owner) {
            ++concurrent;
            local+=item.record.size;
        }
    }
    if (uploads.size()>=16 || concurrent>=2 || local+size>budget || global+size>capacity ||
        count+qint64(uploads.size())>=8192) return "blob_quota";
    auto file=std::make_unique<QFile>(path(id,true));
    if (!file->open(QIODevice::WriteOnly|QIODevice::NewOnly)) return "blob_storage";
    uploads.emplace(id,Upload{{owner,size,0,route},std::move(file),now+timeout});
    return {};
}

QString BlobStore::append(const QUuid &owner,const QUuid &id,qint64 offset,QByteArrayView bytes) {
    const auto found=uploads.find(id);
    if (found==uploads.end() || found->second.record.owner!=owner) return "blob_unavailable";
    auto &upload=found->second;
    if (offset!=upload.file->pos() || bytes.isEmpty() || bytes.size()>part ||
        bytes.size()>upload.record.size-offset) return "blob_range";
    if (upload.file->write(bytes.data(),bytes.size())!=bytes.size()) {
        cancel(owner,id);
        return "blob_storage";
    }
    return {};
}

QString BlobStore::finish(const QUuid &owner,const QUuid &id,qint64 now) {
    const auto found=uploads.find(id);
    if (found==uploads.end() || found->second.record.owner!=owner) return "blob_unavailable";
    auto &upload=found->second;
    if (upload.file->pos()!=upload.record.size || upload.deadline<=now) return "blob_incomplete";
    if (!syncFile(*upload.file)) {
        cancel(owner,id);
        return "blob_storage";
    }
    upload.file->close();
    const auto record=upload.record;
    const auto source=QDir::toNativeSeparators(path(id,true)), target=QDir::toNativeSeparators(path(id));
    if (!publish(source,target)) {
        cancel(owner,id);
        return "blob_storage";
    }
    uploads.erase(found);
    QSqlQuery query(db);
    query.prepare("INSERT INTO objects VALUES(?,?,?,?,?)");
    query.addBindValue(id.toRfc4122());
    query.addBindValue(record.owner.toRfc4122());
    query.addBindValue(record.size);
    query.addBindValue(now+lifetime);
    query.addBindValue(record.route);
    if (query.exec()) return {};
    QFile::remove(path(id));
    return "blob_storage";
}

bool BlobStore::cancel(const QUuid &owner,const QUuid &id) {
    const auto found=uploads.find(id);
    if (found==uploads.end() || found->second.record.owner!=owner) return false;
    const bool removed=found->second.file->remove();
    uploads.erase(found);
    return removed;
}

BlobStore::Record BlobStore::pending(const QUuid &owner,const QUuid &id,qint64 now) const {
    const auto found=uploads.find(id);
    return found!=uploads.end() && found->second.record.owner==owner && found->second.deadline>now ?
        found->second.record : Record{};
}

QByteArray BlobStore::read(const QUuid &id,const Record &record,qint64 offset) {
    if (record.owner.isNull() || offset<0 || offset>=record.size || !ordinary(path(id))) return {};
    QFile file(path(id));
    if (!file.open(QIODevice::ReadOnly) || file.size()!=record.size || !file.seek(offset)) return {};
    const auto size=qMin(part,record.size-offset);
    auto data=file.read(size);
    return data.size()==size ? data : QByteArray{};
}

bool BlobStore::sweep(qint64 now) {
    if (!active) return false;
    bool ok=true;
    for (auto it=uploads.begin();it!=uploads.end();) {
        const auto item=it++;
        if (item->second.deadline<=now) ok=cancel(item->second.record.owner,item->first) && ok;
    }
    QSqlQuery query(db);
    query.prepare("SELECT id FROM objects WHERE expiry<=?");
    query.addBindValue(now);
    if (!query.exec()) return false;
    QList<QUuid> ids;
    while (query.next()) ids.append(QUuid::fromRfc4122(query.value(0).toByteArray()));
    if (query.lastError().isValid()) return false;
    query.finish();
    query.prepare("DELETE FROM objects WHERE id=? AND expiry<=?");
    for (const auto &id : ids) {
        const auto file=path(id);
        if (QFileInfo::exists(file) && !QFile::remove(file)) { ok=false; continue; }
        query.bindValue(0,id.toRfc4122());
        query.bindValue(1,now);
        if (!query.exec()) ok=false;
    }
    return ok;
}
