#pragma once
#include <QString>
#include <functional>
class Panel;
class Phone;
class Guard;

#ifdef CIPHERCHAT_SIMULATOR
void checkpoint(const QByteArray &step);
#endif

namespace Apple {
bool prepare(const QString &root);
bool protect(const QString &path);
bool activate();
void shield();
void post(std::function<void()> job);
#ifdef CIPHERCHAT_SIMULATOR
bool validate(const QString &root);
void observe(Panel *,Phone *,Guard *);
#endif
}
