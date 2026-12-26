#include "paths.h"
#include "privacy.h"
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include "attachment.h"
#ifdef Q_OS_IOS
#include "apple.h"
#endif

namespace Paths {
bool local(const QString &path,bool directory) {
    const QFileInfo info(path);
    return !info.isSymLink() && (directory ? info.isDir() : info.isFile());
}

bool parents(QString path) {
    const auto dir=QFileInfo(path).absolutePath();
    for (const auto type : {QStandardPaths::AppDataLocation,QStandardPaths::CacheLocation}) {
        const auto root=QStandardPaths::writableLocation(type);
        if (root.isEmpty() || (dir!=root && !dir.startsWith(root+"/"))) continue;
        QDir parent(dir);
        while (parent.absolutePath()!=root) {
            if (!local(parent.absolutePath(),true) || !parent.cdUp()) return false;
        }
        return local(root,true);
    }
    return false;
}

bool portrait(const QString &path) {
    return parents(path) && local(path,false);
}
}

bool Privacy::deliver(const QString &source,const QString &target,const std::atomic_bool &cancelled) {
    if (!Paths::parents(source) || !Paths::local(source,false) || !Paths::parents(target) ||
        QFileInfo::exists(target) || cancelled) return false;
    // 认证通过后逐块写入新的私有文件，兼容禁止硬链接的沙箱。
    QFile input(source),output(target);
    if (!input.open(QIODevice::ReadOnly)) return false;
    const auto size=input.size();
    if (size<0 || size>Attachment::limit || !output.open(QIODevice::WriteOnly|QIODevice::NewOnly)) return false;
    bool ok=output.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner);
#ifdef Q_OS_IOS
    ok=ok && Apple::protect(target);
#endif
    while (ok && !cancelled && output.pos()<size) {
        const auto chunk=input.read(Attachment::chunk);
        ok=!chunk.isEmpty() && output.write(chunk)==chunk.size();
    }
    if (ok && output.pos()==size && input.error()==QFileDevice::NoError && output.flush() && !cancelled) return true;
    output.remove();
    return false;
}
