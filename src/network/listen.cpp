#include "network.h"
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    bool ok = false;
    auto port = args.value(3).toUShort(&ok);
    ChatServer server;
    if (args.size() != 4 || !ok || !server.start(args[1], args[2], port)) {
        qCritical("Usage: chat_server server.pem server.key port (listen or certificate error)");
        return 1;
    }
    printf("TLS 1.3 local port %u | test messages, E2EE disabled\n", unsigned(server.port()));
    fflush(stdout);
    return app.exec();
}
