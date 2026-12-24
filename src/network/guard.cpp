#include "guard.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <sodium.h>
#include <windows.h>
#include <wtsapi32.h>

namespace {
bool allowed(int n) { return n==0 || n==1 || n==5 || n==15 || n==30; }
}

Guard::Guard(const QString &path):vault(path) {
    QByteArray bytes;
    const auto status=vault.load(bytes);
    if (status==Vault::Status::Missing) valid=true;
    if (status==Vault::Status::Ok) {
        const auto row=QJsonDocument::fromJson(bytes).object();
        hash=row.value("hash").toString().toLatin1();
        minutes=row.value("minutes").toInt(-1);
        retry=row.value("retry").toInteger(-1);
        failures=row.value("failures").toInt(-1);
        valid=row.value("version")==1 && row.value("hash").isString() && allowed(minutes) &&
            failures>=0 && failures<=10 && retry>=0 && (hash.isEmpty() ||
            (hash.startsWith("$argon2id$") && hash.size()<crypto_pwhash_STRBYTES));
    }
    valid=valid && sodium_init()>=0;
    closed=!valid || enabled();
    if (!valid) issue=QStringLiteral("无法读取应用锁，请检查设备目录或其他实例。");
    idle.start();
    qApp->installEventFilter(this);
    qApp->installNativeEventFilter(this);
    connect(&tick,&QTimer::timeout,this,[this]{
        if (minutes && idle.elapsed()>=minutes*60000) lock();
    });
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6,12,0) && QT_VERSION < QT_VERSION_CHECK(6,13,0)
    // 复用刷新动画所需的计时服务，保持原来的检查周期。
    tick.setTimerType(Qt::PreciseTimer);
#endif
    tick.start(500);
}
Guard::~Guard() {
    watch(0);
    qApp->removeNativeEventFilter(this);
    qApp->removeEventFilter(this);
}
void Guard::watch(quintptr id) {
    if (window) WTSUnRegisterSessionNotification(reinterpret_cast<HWND>(window));
    window=id;
    if (id && !WTSRegisterSessionNotification(reinterpret_cast<HWND>(id),NOTIFY_FOR_THIS_SESSION)) {
        window=0;
        error(QStringLiteral("系统锁屏监听不可用，请手动锁定。"));
    }
}
bool Guard::eventFilter(QObject *,QEvent *event) {
    if (!closed && event->spontaneous() && (event->type()==QEvent::KeyPress ||
        event->type()==QEvent::MouseButtonPress || event->type()==QEvent::Wheel ||
        event->type()==QEvent::TouchBegin || event->type()==QEvent::MouseMove)) idle.restart();
    return false;
}
bool Guard::nativeEventFilter(const QByteArray &,void *data,qintptr *) {
    const auto *msg=static_cast<MSG *>(data);
    if ((msg->message==WM_WTSSESSION_CHANGE && msg->wParam==WTS_SESSION_LOCK) ||
        (msg->message==WM_POWERBROADCAST && (msg->wParam==PBT_APMSUSPEND ||
         msg->wParam==PBT_APMRESUMEAUTOMATIC || msg->wParam==PBT_APMRESUMESUSPEND))) lock();
    return false;
}
bool Guard::error(QString text) {
    issue=text;
    emit changed();
    return false;
}
bool Guard::save() {
    const QJsonObject row{{"version",1},{"hash",QString::fromLatin1(hash)},{"minutes",minutes},
                          {"retry",retry},{"failures",failures}};
    return vault.save(QJsonDocument(row).toJson(QJsonDocument::Compact))==Vault::Status::Ok;
}
void Guard::lock() {
    if (closed || !enabled()) return;
    closed=true;
    issue.clear();
    emit changed();
    emit switched();
}
bool Guard::check(const QString &password) {
    if (!valid) return false;
    if (!enabled()) return true;
    const auto now=QDateTime::currentSecsSinceEpoch();
    if (retry>now) return error(QStringLiteral("请在 %1 秒后重试").arg(retry-now));
    auto bytes=password.toUtf8();
    auto wipe=qScopeGuard([&]{sodium_memzero(bytes.data(),bytes.size());});
    if (bytes.size()>256 || crypto_pwhash_str_verify(hash.constData(),bytes.constData(),bytes.size())!=0) {
        failures=qMin(10,failures+1);
        if (failures>=3) retry=now+(5LL<<(failures-3));
        if (!save()) {
            valid=false;
            lock();
            return error(QStringLiteral("应用锁记录无法保存，请检查存储。"));
        }
        return error(QStringLiteral("本机应用锁口令错误"));
    }
    return true;
}
bool Guard::unlock(QString password) {
    if (!closed || !check(password)) return false;
    failures=0; retry=0;
    if (!save()) return error(QStringLiteral("应用锁记录无法保存"));
    closed=false;
    idle.restart();
    issue.clear();
    emit changed();
    emit switched();
    return true;
}
bool Guard::configure(QString previous,QString password,int interval,bool disable) {
    if (closed || !allowed(interval) || !check(previous)) return false;
    QByteArray next;
    if (!disable) {
        auto bytes=password.toUtf8();
        auto wipe=qScopeGuard([&]{sodium_memzero(bytes.data(),bytes.size());});
        if (password.size()<8) return error(QStringLiteral("请设置至少 8 个字符。"));
        if (bytes.size()>256) return error(QStringLiteral("口令过长，请缩短后再试。"));
        next.resize(crypto_pwhash_STRBYTES);
        if (crypto_pwhash_str_alg(next.data(),bytes.constData(),bytes.size(),3,64*1024*1024,
                                  crypto_pwhash_ALG_ARGON2ID13)!=0) return error(QStringLiteral("口令保护失败"));
        next.truncate(next.indexOf(char(0)));
    }
    const auto old=minutes;
    hash.swap(next); minutes=interval;
    failures=0; retry=0;
    if (!save()) {
        hash.swap(next); minutes=old;
        return error(QStringLiteral("应用锁配置未保存"));
    }
    idle.restart();
    issue.clear();
    emit changed();
    return true;
}
