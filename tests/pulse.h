#pragma once
#include <QDebug>
#include <QElapsedTimer>
#include <QTimer>

// 只记录测试所用的时间，不参与业务和断言。
class Pulse final {
public:
    explicit Pulse(const char *name) : name(name) {
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6,12,0) && QT_VERSION < QT_VERSION_CHECK(6,13,0)
        // 与桌面应用锁的检查周期和计时方式一致。
        timer.setTimerType(Qt::PreciseTimer);
#endif
        QObject::connect(&timer,&QTimer::timeout,&timer,[this]{
            const auto now=elapsed.elapsed();
            const auto gap=now-last;
            if (gap>1500) qInfo()<<this->name<<"gap-ms"<<gap<<"at"<<now;
            peak=qMax(peak,gap);
            last=now;
            ++samples;
        });
    }
    ~Pulse() { finish(); }

    bool start() {
        elapsed.start();
        timer.start(500);
        mark("monitor");
        return timer.isActive();
    }
    void mark(const char *stage) const {
        qInfo().nospace()<<name<<"-ms "<<stage<<" "<<elapsed.elapsed();
    }
    void finish() {
        if (!timer.isActive()) return;
        timer.stop();
        qInfo()<<name<<"samples"<<samples<<"max-ms"<<qMax(peak,elapsed.elapsed()-last);
    }

private:
    const char *name;
    QElapsedTimer elapsed;
    QTimer timer;
    qint64 last=0, peak=0;
    int samples=0;
};
