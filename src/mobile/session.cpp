#include "guard.h"

// 系统锁屏和前后台状态由移动端入口统一处理。
void Guard::watch(quintptr) {}
bool Guard::nativeEventFilter(const QByteArray &,void *,qintptr *) {
    return false;
}
