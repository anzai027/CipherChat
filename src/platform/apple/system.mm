#include "apple.h"
#include "guard.h"
#include "phone.h"
#include <QDateTime>
#include <QCoreApplication>
#include <atomic>
#include <QPointer>
#include <QSslSocket>
#include <QtPlugin>
#import <UIKit/UIKit.h>
#import <Network/Network.h>
#import <LocalAuthentication/LocalAuthentication.h>

Q_IMPORT_PLUGIN(QTlsBackendOpenSSL)
Q_IMPORT_PLUGIN(QSQLiteDriverPlugin)

namespace {
LAContext *attempt;
std::atomic_bool scanning=false;
NSMutableArray<UIView *> *covers;
void hide() {
    [attempt invalidate];
    attempt=nil;
    scanning=false;
    if (!covers) covers=[NSMutableArray array];
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class]) continue;
        for (UIWindow *window in ((UIWindowScene *)scene).windows) {
            if (window.hidden || !window.rootViewController ||
                (!window.isKeyWindow && window.windowLevel!=UIWindowLevelNormal)) continue;
            bool found=false;
            for (UIView *item in covers) if (item.superview==window) { found=true; break; }
            if (found) continue;
            UIView *cover=[[UIView alloc] initWithFrame:window.bounds];
            cover.accessibilityViewIsModal=YES;
            cover.isAccessibilityElement=YES;
            cover.accessibilityLabel=@"CipherChat";
            cover.backgroundColor=[UIColor colorWithRed:0.063 green:0.247 blue:0.212 alpha:1.0];
            cover.autoresizingMask=UIViewAutoresizingFlexibleHeight|UIViewAutoresizingFlexibleWidth;
            [window addSubview:cover];
            [covers addObject:cover];
        }
    }
}
}

void Apple::shield() {
    NSNotificationCenter *center=NSNotificationCenter.defaultCenter;
    [center addObserverForName:UISceneWillDeactivateNotification object:nil queue:NSOperationQueue.mainQueue
        usingBlock:^(NSNotification *) {
            if (!attempt) hide();
        }];
    [center addObserverForName:UISceneDidEnterBackgroundNotification object:nil queue:NSOperationQueue.mainQueue
        usingBlock:^(NSNotification *) { hide(); }];
    [center addObserverForName:UISceneDidActivateNotification object:nil queue:NSOperationQueue.mainQueue
        usingBlock:^(NSNotification *) {
            for (UIView *item in covers) [item removeFromSuperview];
            [covers removeAllObjects];
        }];
}

bool Apple::activate() {
#ifdef CIPHERCHAT_SIMULATOR
    checkpoint("TLS backends "+QSslSocket::availableBackends().join(",").toLatin1());
#endif
    if (QSslSocket::activeBackend()!="openssl" && !QSslSocket::setActiveBackend("openssl")) return false;
    return QSslSocket::supportsSsl() && QSslSocket::isProtocolSupported(QSsl::TlsV1_3,"openssl");
}

void Phone::appearance(int mode) {
    dispatch_async(dispatch_get_main_queue(),^{
        const auto style=mode==2 ? UIUserInterfaceStyleDark :
            mode==1 ? UIUserInterfaceStyleLight : UIUserInterfaceStyleUnspecified;
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if (![scene isKindOfClass:UIWindowScene.class]) continue;
            for (UIWindow *window in ((UIWindowScene *)scene).windows)
                if (window.windowLevel==UIWindowLevelNormal) window.overrideUserInterfaceStyle=style;
        }
    });
}

// iOS 在首次访问局域网时由系统弹出权限提示。
bool Phone::needsLocal() const { return false; }
void Phone::allowLocal() {}
bool Phone::apple() const { return true; }
qreal Phone::scale() const {
    const auto size=[UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize;
    return qBound(0.85,size/17.0,2.0);
}

bool Phone::reduced() const { return UIAccessibilityIsReduceMotionEnabled(); }
int Phone::available() const { return 0; }
bool Phone::notifications() const { return false; }
void Phone::request() { emit toast("此版本仅在应用内提醒，回到前台后收取离线消息"); }
void Phone::minimize() {}
void Phone::copy(const QString &text) {
    if (guard.locked() || text.isEmpty()) return;
    // 异步执行前持有文本副本，避免借用调用方的临时引用。
    NSString *content=[text.toNSString() copy];
    dispatch_async(dispatch_get_main_queue(),^{
        if (UIApplication.sharedApplication.applicationState!=UIApplicationStateActive) return;
        [UIPasteboard.generalPasteboard setItems:@[@{@"public.utf8-plain-text":content}]
        options:@{UIPasteboardOptionLocalOnly:@YES,
                  UIPasteboardOptionExpirationDate:[NSDate dateWithTimeIntervalSinceNow:60]}];
    });
}

bool Guard::supported() const {
    return [[LAContext new] canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics error:nil];
}

void Guard::biometrics(QString password,bool enable) {
    if (closed || !enabled() || scanning || !check(password)) return;
    if (!enable) {
        const auto previous=domain;
        domain.clear();
        if (!save()) {
            domain=previous;
            error("无法保存设置");
        } else {
            issue.clear();
            emit changed();
        }
        return;
    }
    authenticate(true);
}

void Guard::authenticate(bool enroll) {
    if (!valid || !enabled() || scanning || closed==enroll || (!enroll && domain.isEmpty())) return;
    if (retry>QDateTime::currentSecsSinceEpoch()) { error("请稍后再试"); return; }
    LAContext *context=[LAContext new];
    context.localizedFallbackTitle=@"";
    if (![context canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics error:nil]) {
        error("生物识别不可用，请使用应用锁口令");
        return;
    }
    const QPointer<Guard> owner(this);
    scanning=true;
    dispatch_async(dispatch_get_main_queue(),^{
    if (!scanning || UIApplication.sharedApplication.applicationState!=UIApplicationStateActive) {
        scanning=false;
        return;
    }
    attempt=context;
    [context evaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
            localizedReason:enroll ? @"允许本人使用生物识别解锁 CipherChat" : @"解锁 CipherChat"
            reply:^(BOOL success,NSError *) {
        dispatch_async(dispatch_get_main_queue(),^{
            if (attempt!=context) return;
            attempt=nil;
            Apple::post([owner,enroll,context,success] {
            if (!scanning.exchange(false)) return;
            if (!owner || !owner->valid || !owner->enabled() || owner->closed==enroll ||
                owner->retry>QDateTime::currentSecsSinceEpoch()) return;
            NSData *state=context.domainState.biometry.stateHash;
            if (!success || !state.length) {
                owner->error("未完成生物识别，可输入应用锁口令");
                return;
            }
            const auto value=QByteArray::fromNSData(state);
            if (enroll) {
                const auto previous=owner->domain;
                owner->domain=value;
                if (!owner->save()) {
                    owner->domain=previous;
                    owner->error("无法保存设置");
                    return;
                }
                owner->issue.clear();
                emit owner->changed();
            } else if (value!=owner->domain) {
                owner->error("生物识别信息已变化，请使用应用锁口令");
            } else {
                owner->open();
            }
            });
        });
    }];
    });
}

void Phone::attach() {
    nw_path_monitor_t monitor=nw_path_monitor_create();
    if (!monitor) return;
    QPointer<Phone> owner=this;
    nw_path_monitor_set_queue(monitor,dispatch_get_main_queue());
    nw_path_monitor_set_update_handler(monitor,^(nw_path_t path) {
        // 网络状态只通知已登录会话，首次连接仍以实际握手为准。
        const bool online=nw_path_get_status(path)!=nw_path_status_unsatisfied;
        Apple::post([owner,online] { if (owner) owner->network(online); });
    });
    connect(this,&QObject::destroyed,[monitor] { nw_path_monitor_cancel(monitor); });
    nw_path_monitor_start(monitor);
}

void Phone::alert(const QString &) {}
void Phone::dismiss() {}
void Phone::selected(const QString &) {}
