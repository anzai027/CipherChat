#pragma once
#include <QString>
#include <functional>
#ifdef __OBJC__
#import <Foundation/Foundation.h>
namespace Apple {
struct Drop {
    NSArray<NSItemProvider *> *items;
};
}
#endif
class Panel;
class Phone;
class Guard;

#ifdef CIPHERCHAT_SIMULATOR
void checkpoint(const QByteArray &step);
#endif

namespace Apple {
bool prepare(const QString &root,bool *existing=nullptr);
bool protect(const QString &path);
bool activate();
void shield();
void post(std::function<void()> job);
#ifdef CIPHERCHAT_SIMULATOR
bool validate(const QString &root);
bool sample(Phone *,const QString &dir);
bool keycheck(const QString &root);
void observe(Panel *,Phone *,Guard *);
#endif
}
