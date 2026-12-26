#include "guard.h"
#include "panel.h"
#include "phone.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QStandardPaths>
#include <QWindow>
#ifdef Q_OS_IOS
#include "apple.h"
#ifdef CIPHERCHAT_SIMULATOR
#include <QQmlError>
#endif
#endif

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    app.setOrganizationName("CipherChat");
    app.setApplicationName("CipherChat");
    const auto root=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (root.isEmpty() || !QDir().mkpath(root+"/scratch")) return 1;
#ifdef Q_OS_IOS
#ifdef CIPHERCHAT_SIMULATOR
    checkpoint("application");
#endif
    Apple::shield();
    const bool tls=Apple::activate();
#ifdef CIPHERCHAT_SIMULATOR
    checkpoint(tls ? "TLS OK" : "TLS failure");
#endif
    const bool ready=tls && Apple::prepare(root);
    if (!ready || !Apple::protect(root+"/scratch")) {
#ifdef CIPHERCHAT_SIMULATOR
        checkpoint(ready ? "scratch failure" : "startup failure");
        qWarning("Simulator startup failed: TLS=%d storage=%d",int(tls),int(ready));
#endif
        QQmlApplicationEngine warning;
        warning.load(QUrl("qrc:/Unavailable.qml"));
        return warning.rootObjects().isEmpty() ? 1 : app.exec();
    }
#ifdef CIPHERCHAT_SIMULATOR
    extern bool validate(const QString &root);
    checkpoint("storage OK");
    if (!validate(root)) return 2;
    checkpoint("validation OK");
#endif
#endif
    QDir scratch(root+"/scratch");
    // 仅清理本应用上次异常退出遗留的文件。
    for (const auto &name:scratch.entryList({"job-??????"},QDir::Dirs|QDir::NoSymLinks))
        QDir(scratch.filePath(name)).removeRecursively();

    Guard guard(root+"/privacy.vault");
    std::unique_ptr<Panel> panel;
    std::unique_ptr<Phone> phone;
    std::unique_ptr<QQmlApplicationEngine> view;
    auto show=[&] {
        view.reset();
        phone.reset();
        panel.reset();
        phone=std::make_unique<Phone>(root,guard);
        view=std::make_unique<QQmlApplicationEngine>();
#ifdef Q_OS_IOS
        view->setInitialProperties({{"flags",QVariant::fromValue(Qt::Window|Qt::ExpandedClientAreaHint)}});
#endif
#ifdef CIPHERCHAT_SIMULATOR
        QObject::connect(view.get(),&QQmlEngine::warnings,view.get(),[](const QList<QQmlError> &errors) {
            for (const auto &item:errors)
                checkpoint("QML "+item.url().fileName().toUtf8()+":"+QByteArray::number(item.line()));
        });
#endif
        view->rootContext()->setContextProperty("guard",&guard);
        view->rootContext()->setContextProperty("phone",phone.get());
        if (!guard.locked()) {
            if (!phone->prepare()) {
#ifdef Q_OS_IOS
                view->load(QUrl("qrc:/Unavailable.qml"));
                return !view->rootObjects().isEmpty();
#else
                return false;
#endif
            }
            const auto path=phone->profile();
            if (!QDir().mkpath(path)) return false;
#ifdef Q_OS_IOS
            if (!Apple::protect(path)) return false;
#endif
            panel=std::make_unique<Panel>(path+"/device.vault",true,root+"/scratch");
            phone->bind(panel.get());
            panel->bind(*view);
        }
        view->load(QUrl(panel ? "qrc:/Mobile.qml" : "qrc:/Locked.qml"));
#ifdef CIPHERCHAT_SIMULATOR
        extern void inspect(QQmlApplicationEngine &,Panel *,Phone *);
        checkpoint(view->rootObjects().isEmpty() ? "QML failure" : "QML OK");
        if (!view->rootObjects().isEmpty()) inspect(*view,panel.get(),phone.get());
#endif
        return !view->rootObjects().isEmpty();
    };
    std::function<void()> launch;
    launch=[&] {
        if (!show()) return app.exit(1);
        QObject::connect(phone.get(),&Phone::reload,&app,launch,Qt::QueuedConnection);
    };
    QObject::connect(&guard,&Guard::switched,&app,[&] {
        if (!guard.locked() && !panel) QTimer::singleShot(0,&app,launch);
        if (guard.locked() && panel) {
            panel->setReading(false);
            panel->cancelFile();
        }
    });
    QObject::connect(&app,&QGuiApplication::applicationStateChanged,&app,[&](Qt::ApplicationState state) {
        if (state!=Qt::ApplicationActive && panel) panel->setReading(false);
        if (state==Qt::ApplicationSuspended || state==Qt::ApplicationHidden) guard.lock();
    });
    app.setQuitOnLastWindowClosed(false);
    if (!show()) return 1;
    QObject::connect(phone.get(),&Phone::reload,&app,launch,Qt::QueuedConnection);
    return app.exec();
}
