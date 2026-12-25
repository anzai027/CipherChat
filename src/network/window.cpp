#include "frames.h"
#ifdef CIPHERCHAT_LEGACY_TEST
#include "desktop.h"
#else
#include "panel.h"
#include "guard.h"
#include <QSettings>
#include <QWindow>
#endif
#include <QGuiApplication>
#include <QIcon>
#if defined(Q_OS_WIN) && !defined(CIPHERCHAT_LEGACY_TEST)
#include <windows.h>
#include <shobjidl.h>
#endif
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char **argv) {
    configureFrames();
#if defined(Q_OS_WIN) && !defined(CIPHERCHAT_LEGACY_TEST)
    if (FAILED(SetCurrentProcessExplicitAppUserModelID(L"CipherChat.Desktop")))
        qWarning("Cannot set application ID");
#endif
    QGuiApplication app(argc, argv);
    QIcon icon(":/brand.ico");
    if (icon.isNull()) icon=QIcon(":/brand.png");
    app.setWindowIcon(icon);
    app.setOrganizationName("CipherChat");
    app.setApplicationName("CipherChat Desktop");
    auto args = app.arguments();
    bool local=false, reduced=false;
    while (args.size()>1) {
        if (!local && args[1]=="--local") local=true;
        else if (!reduced && args[1]=="--reduce-motion") reduced=true;
        else break;
        args.removeAt(1);
    }
    bool ok;
    auto port = args.value(2).toUShort(&ok);
    const bool smoke = args.size() == 2 && args[1] == "--smoke-test";
    if (!smoke && args.size()!=1 && (local || !ok || args.size()!=5)) {
        qCritical("Usage: cipherchat [--reduce-motion] [--local | host port ca.pem nickname]");
        return 1;
    }
#ifdef CIPHERCHAT_LEGACY_TEST
    Desktop client;
#else
    QString root = qEnvironmentVariable("CIPHERCHAT_PROFILE");
    if (root.isEmpty()) root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const bool preset=QFile::exists(":/trust/azure.txt");
    if (preset && !local && (Panel::azure().isEmpty() || !QFile::exists(":/trust/ca.pem"))) return 1;
    if (local || preset) root=QDir(root).filePath(local ? "local" : "azure");
    if (!QDir().mkpath(root)) return 1;
    if (local && qEnvironmentVariableIsSet("CIPHERCHAT_LOCAL_CA")) {
        const auto ca=qEnvironmentVariable("CIPHERCHAT_LOCAL_CA");
        if (!QFileInfo(ca).isFile()) return 1;
        QSettings settings(QDir(root).filePath("device.vault.connection.ini"),QSettings::IniFormat);
        settings.setValue("connection/address","127.0.0.1");
        settings.setValue("connection/number",18443);
        settings.setValue("connection/mode","custom");
        settings.setValue("connection/path",ca);
        settings.sync();
        if (settings.status()!=QSettings::NoError) return 1;
    }
    Guard guard(QDir(root).filePath("privacy.vault"));
    std::unique_ptr<Panel> panel;
    BOOL effects=TRUE;
    std::unique_ptr<QQmlApplicationEngine> view;
    auto update=[&] {
        BOOL current=TRUE;
        if (!reduced && SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&current,0) && current!=effects) {
            effects=current;
            if (view) view->rootContext()->setContextProperty("reducedMotion",!effects);
        }
    };
    auto present=[&] {
        guard.watch(0);
        view.reset();
        update();
        if (!guard.locked()) panel.reset();
        view=std::make_unique<QQmlApplicationEngine>();
        QObject::connect(&app,&QGuiApplication::applicationStateChanged,view.get(),[update](Qt::ApplicationState state) {
            if (state==Qt::ApplicationActive) update();
        });
        view->rootContext()->setContextProperty("guard",&guard);
        view->rootContext()->setContextProperty("reducedMotion",reduced || !effects);
        if (!guard.locked()) {
            panel=std::make_unique<Panel>(QDir(root).filePath("device.vault"),true);
            panel->bind(*view);
        }
        view->load(QUrl(guard.locked() ? "qrc:/Lock.qml" : "qrc:/Chat.qml"));
        if (view->rootObjects().isEmpty()) return false;
        auto *window=qobject_cast<QWindow *>(view->rootObjects().first());
        if (!window) return false;
        guard.watch(window->winId());
        return true;
    };
    QObject::connect(&guard,&Guard::switched,&app,[&]{
        if (panel) panel->suspend();
        for (auto *window:app.topLevelWindows()) window->hide();
        QTimer::singleShot(0,&app,[&]{ if (!present()) app.exit(1); });
    });
    if (!present()) return 1;
    if (args.size()==5 && panel) panel->login(args[1],port,args[3],args[4]);
#endif
#ifdef CIPHERCHAT_LEGACY_TEST
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("chat",&client);
    engine.rootContext()->setContextProperty("reducedMotion",reduced);
    engine.load(QUrl("qrc:/Chat.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    if (args.size()==5) client.login(args[1],port,args[3],args[4]);
#endif
    if (smoke) QTimer::singleShot(0,&app,&QCoreApplication::quit);
    return app.exec();
}
