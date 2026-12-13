#pragma once
#include <QString>
#include <atomic>

namespace Privacy {
QByteArray code(const QByteArray &data);
QByteArray decode(const QString &path);
bool deliver(const QString &source,const QString &target,const std::atomic_bool &cancelled);
QByteArray preview(const QString &path,const QString &media,const QString &name);
}
