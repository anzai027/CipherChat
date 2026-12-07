#include "network.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    const auto args = app.arguments();
    bool ok;
    auto port = args.value(2).toUShort(&ok);
    if (!ok || args.size() != 5) {
        qCritical("Usage: chat_client host port ca.pem nickname");
        return 1;
    }
    ChatClient client;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("chat", &client);
    engine.rootContext()->setContextProperty("nick", args[4]);
    engine.load(QUrl("qrc:/Chat.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    client.open(args[1], port, args[3], args[4]);
    return app.exec();
}
