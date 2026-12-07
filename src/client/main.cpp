#include <cstdlib>

#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QWindow>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.loadFromModule("CipherChat", "Main");

    const auto roots = engine.rootObjects();
    if (roots.size() != 1) {
        return EXIT_FAILURE;
    }

    const auto *window = qobject_cast<QWindow *>(roots.first());
    if (!window || !window->isVisible()) {
        return EXIT_FAILURE;
    }

    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        QTimer::singleShot(0, &app, &QCoreApplication::quit);
    }

    return app.exec();
}
