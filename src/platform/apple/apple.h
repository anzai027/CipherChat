#pragma once
#include <QString>

namespace Apple {
bool prepare(const QString &root);
bool protect(const QString &path);
bool activate();
void shield();
}
