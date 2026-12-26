#pragma once
#include <QString>

#ifdef CIPHERCHAT_SIMULATOR
void checkpoint(const QByteArray &step);
#endif

namespace Apple {
bool prepare(const QString &root);
bool protect(const QString &path);
bool activate();
void shield();
}
