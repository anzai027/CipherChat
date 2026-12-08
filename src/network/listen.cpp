#include "network.h"
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    bool ok = false;
    auto port = args.value(3).toUShort(&ok);
    ChatServer server;
    if (args.size() != 4 || !ok) {
        fputs("Usage: chat_server server.pem server.key port\n", stderr);
        return 1;
    }
    const auto reason = server.start(args[1], args[2], port);
    if (!reason.isEmpty()) {
        fprintf(stderr, "%s\n", qPrintable(reason));
        return 1;
    }
    printf("TLS 1.3 local port %u | test messages, E2EE disabled\n", unsigned(server.port()));
    fflush(stdout);
    return app.exec();
}
