#pragma once
#include "vault.h"
#include <QAbstractNativeEventFilter>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class Guard final : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool locked READ locked NOTIFY changed)
    Q_PROPERTY(int minutes READ interval NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
#ifdef Q_OS_IOS
    Q_PROPERTY(bool supported READ supported NOTIFY changed)
    Q_PROPERTY(bool enrolled READ enrolled NOTIFY changed)
#endif
public:
#ifdef Q_OS_IOS
    bool supported() const;
    bool enrolled() const { return !domain.isEmpty(); }
    Q_INVOKABLE void biometrics(QString password,bool enable);
    Q_INVOKABLE void face() { authenticate(false); }
#endif
    explicit Guard(const QString &path);
    ~Guard() override;
    bool enabled() const { return !hash.isEmpty(); }
    bool locked() const { return closed; }
    int interval() const { return minutes; }
    QString warning() const { return issue; }
    Q_INVOKABLE void lock();
    Q_INVOKABLE bool unlock(QString password);
    Q_INVOKABLE bool configure(QString previous,QString password,int interval,bool disable);
    bool nativeEventFilter(const QByteArray &,void *,qintptr *) override;
    bool eventFilter(QObject *,QEvent *) override;
    void watch(quintptr id);
#ifdef CIPHERCHAT_NATIVE
    void touch() { if (!closed) idle.restart(); }
#endif
signals:
    void changed();
    void switched();
private:
    bool error(QString text);
    bool check(const QString &password);
    bool save();
    bool open();
#ifdef Q_OS_IOS
    QByteArray domain;
    void authenticate(bool enroll);
#endif
    Vault vault;
    QByteArray hash;
    QString issue;
    int minutes=5, failures=0;
    qint64 retry=0;
    bool closed=true, valid=false;
    quintptr window=0;
    QTimer tick;
    QElapsedTimer idle;
};
