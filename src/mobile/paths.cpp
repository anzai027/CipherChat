#include "paths.h"
#include "privacy.h"
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <unistd.h>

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
    // 只在私有目录建立已认证文件，且不覆盖已有路径。
    if (::link(QFile::encodeName(source).constData(),QFile::encodeName(target).constData())!=0) return false;
    if (!cancelled) return true;
    QFile::remove(target);
    return false;
}
