#pragma once
#include "device.h"

// 只有合成测试进程安装回调。
namespace probe {
using Sink = void (*)(const char *, const Device::Group &, const QUuid &, const QUuid &, qint64);
inline thread_local Sink sink=nullptr;
inline void point(const char *stage,const Device::Group &group={},const QUuid &id={},
                  const QUuid &peer={},qint64 value=0) {
    if (sink) sink(stage,group,id,peer,value);
}
}
