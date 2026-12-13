#ifdef CIPHERCHAT_LEGACY_TEST
#include "desktop.h"
#else
#include "panel.h"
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
    const auto args = app.arguments();
    bool ok;
    auto port = args.value(2).toUShort(&ok);
    const bool smoke = args.size() == 2 && args[1] == "--smoke-test";
    if (!smoke && args.size() != 1 && (!ok || args.size() != 5)) {
        qCritical("Usage: chat_client host port ca.pem nickname");
        return 1;
    }
#ifdef CIPHERCHAT_LEGACY_TEST
    Desktop client;
#else
    QString root = qEnvironmentVariable("CIPHERCHAT_PROFILE");
    if (root.isEmpty()) root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!QDir().mkpath(root)) return 1;
    Panel client(QDir(root).filePath("device.vault"),true);
#endif
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("chat", &client);
#if defined(Q_OS_WIN) && !defined(CIPHERCHAT_LEGACY_TEST)
    BOOL effects=TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&effects,0))
        engine.rootContext()->setContextProperty("reducedMotion",!effects);
#endif

    engine.load(QUrl("qrc:/Chat.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    if (smoke) QTimer::singleShot(0, &app, &QCoreApplication::quit);
    if (args.size() == 5) client.login(args[1], port, args[3], args[4]);
    return app.exec();
}
