#if !__has_feature(objc_arc)
#error Objective-C++ requires ARC
#endif
#import "Core.h"
#include "apple.h"
#include "bridge.h"
#include <QCoreApplication>
#include <QDir>
#include <QPointer>
#include <QStandardPaths>
#include <QThread>
#include <sodium.h>

namespace {
// 整个进程只有一套业务对象，窗口切换不会重建设备或网络连接。
QObject *dispatcher=nullptr;
Mobile::Bridge *bridge=nullptr;
using Receiver=void (^)(NSDictionary<NSString *, id> *);
Receiver callback;

void deliver(NSDictionary *data) {
    dispatch_async(dispatch_get_main_queue(),^{
        if (callback) callback(data);
    });
}

void setup() {
    @autoreleasepool {
        const auto root=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
#ifdef CIPHERCHAT_SIMULATOR
        checkpoint("core");
#endif
        bool existing=false;
        if (!Apple::activate() || !Mobile::prepare(root) || !Apple::prepare(root,&existing) || !Apple::protect(root+"/scratch")) {
            deliver(@{@"failure":@"无法安全打开本机资料。请先解锁设备，确认沿用原签名和应用标识。保留应用，不要卸载。"});
            return;
        }
#ifdef CIPHERCHAT_SIMULATOR
        checkpoint(existing ? "Existing protected marker" : "New protected marker");
        if (!Apple::validate(root)) {
            deliver(@{@"failure":@"模拟器存储核验失败"});
            return;
        }
#endif
        // 只告知是否读回了原有标记，不传密钥和系统账号。
        deliver(@{@"existing":@(existing)});
        bridge=new Mobile::Bridge(root,[](const QByteArray &bytes){
            @autoreleasepool {
                id data=[NSJSONSerialization JSONObjectWithData:bytes.toNSData() options:0 error:nil];
                if ([data isKindOfClass:NSDictionary.class]) deliver(data);
            }
        });
        bridge->setParent(dispatcher);
        bridge->start();
    }
}
}

void Apple::post(std::function<void()> job) {
    QMetaObject::invokeMethod(dispatcher,[job=std::move(job)]{
        @autoreleasepool { job(); }
    },Qt::QueuedConnection);
}

@implementation CCCore
+ (void)start:(Receiver)receive {
    NSAssert(NSThread.isMainThread,@"Main queue only");
    callback=[receive copy];
    if (dispatcher) {
        Apple::post([]{ if (bridge) bridge->request(); });
        return;
    }
    static int count=1;
    static char name[]="CipherChat";
    static char *args[]={name,nullptr};
    auto app=new QCoreApplication(count,args);
    app->setOrganizationName("CipherChat");
    app->setApplicationName("CipherChat");
    Apple::shield();
    auto thread=new QThread(app);
    thread->setObjectName("CipherChat.Mobile");
    dispatcher=new QObject;
    dispatcher->moveToThread(thread);
    QObject::connect(thread,&QThread::finished,dispatcher,&QObject::deleteLater);
    thread->start();
    Apple::post(setup);
}
+ (void)drop:(NSArray<NSItemProvider *> *)items key:(NSString *)key epoch:(NSInteger)epoch {
    if (!dispatcher || !items.count || items.count>20 || key.length>128) return;
    auto offer=std::make_shared<Apple::Drop>();
    offer->items=[items copy];
    Apple::post([offer,id=QString::fromNSString(key),epoch]{
        if (bridge) bridge->drop(offer,id,int(epoch));
    });
}
+ (void)send:(NSDictionary<NSString *, id> *)command {
    if (!dispatcher || ![NSJSONSerialization isValidJSONObject:command]) return;
    // 先取值再跨线程，不捕获来自 Swift 的临时字典或借用缓冲区。
    NSData *data=[NSJSONSerialization dataWithJSONObject:command options:0 error:nil];
    if (!data || data.length>128*1024) return;
    auto bytes=std::make_shared<QByteArray>(static_cast<const char *>(data.bytes),qsizetype(data.length));
    Apple::post([bytes]{
        if (bridge) bridge->call(*bytes);
        sodium_memzero(bytes->data(),size_t(bytes->size()));
    });
}
@end
