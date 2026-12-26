#pragma once
#include <QString>

namespace Paths {
bool local(const QString &path,bool directory);
bool parents(QString path);
bool portrait(const QString &path);
}
