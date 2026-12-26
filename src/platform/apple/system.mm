#include "apple.h"
#include "guard.h"
#include "phone.h"
#include <QDateTime>
#include <QGuiApplication>
#include <QPointer>
#include <QSslSocket>
#include <QtPlugin>
#import <UIKit/UIKit.h>
#import <LocalAuthentication/LocalAuthentication.h>

Q_IMPORT_PLUGIN(QTlsBackendOpenSSL)

namespace {
LAContext *attempt;
UIView *cover;
void hide() {
    [attempt invalidate];
    attempt=nil;
    if (cover) return;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class]) continue;
        for (UIWindow *window in ((UIWindowScene *)scene).windows) {
            if (!window.isKeyWindow) continue;
            cover=[[UIView alloc] initWithFrame:window.bounds];
            cover.backgroundColor=[UIColor colorWithRed:0.063 green:0.247 blue:0.212 alpha:1.0];
            cover.autoresizingMask=UIViewAutoresizingFlexibleHeight|UIViewAutoresizingFlexibleWidth;
            [window addSubview:cover];
            return;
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
            [cover removeFromSuperview];
            cover=nil;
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
    QMetaObject::invokeMethod(this,[mode] {
        const auto style=mode==2 ? UIUserInterfaceStyleDark :
            mode==1 ? UIUserInterfaceStyleLight : UIUserInterfaceStyleUnspecified;
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if (![scene isKindOfClass:UIWindowScene.class]) continue;
            for (UIWindow *window in ((UIWindowScene *)scene).windows)
                if (window.windowLevel==UIWindowLevelNormal) window.overrideUserInterfaceStyle=style;
        }
    },Qt::QueuedConnection);
}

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
    [UIPasteboard.generalPasteboard setItems:@[@{@"public.utf8-plain-text":text.toNSString()}]
        options:@{UIPasteboardOptionLocalOnly:@YES,
                  UIPasteboardOptionExpirationDate:[NSDate dateWithTimeIntervalSinceNow:60]}];
}

bool Guard::supported() const {
    return [[LAContext new] canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics error:nil];
}

void Guard::biometrics(QString password,bool enable) {
    if (closed || !enabled() || attempt || !check(password)) return;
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
    if (!valid || !enabled() || attempt || closed==enroll || (!enroll && domain.isEmpty())) return;
    if (retry>QDateTime::currentSecsSinceEpoch()) { error("请稍后再试"); return; }
    LAContext *context=[LAContext new];
    context.localizedFallbackTitle=@"";
    if (![context canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics error:nil]) {
        error("生物识别不可用，请使用应用锁口令");
        return;
    }
    attempt=context;
    const QPointer<Guard> owner(this);
    [context evaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
            localizedReason:enroll ? @"允许本人使用生物识别解锁 CipherChat" : @"解锁 CipherChat"
            reply:^(BOOL success,NSError *) {
        dispatch_async(dispatch_get_main_queue(),^{
            if (attempt!=context) return;
            attempt=nil;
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
    }];
}

#ifdef CIPHERCHAT_SIMULATOR
void rotate(bool wide) {
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class] ||
            scene.activationState!=UISceneActivationStateForegroundActive) continue;
        auto mask=wide ? UIInterfaceOrientationMaskLandscapeRight : UIInterfaceOrientationMaskPortrait;
        auto *prefs=[[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:mask];
        [(UIWindowScene *)scene requestGeometryUpdateWithPreferences:prefs errorHandler:^(NSError *error) {
            qWarning("Orientation request failed (%ld)",long(error.code));
        }];
    }
}
#endif

void Phone::attach() {}
void Phone::alert(const QString &) {}
void Phone::dismiss() {}
void Phone::selected(const QString &) {}
