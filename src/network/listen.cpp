#include "network.h"
#include <cstdio>
#ifndef CIPHERCHAT_LEGACY_TEST
#include "secure.h"
#include "accounts.h"
#include "spool.h"
#endif

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    bool ok = false;
    auto port = args.value(3).toUShort(&ok);
#ifdef CIPHERCHAT_LEGACY_TEST
    ChatServer server;
#else
    QString root = qEnvironmentVariable("CIPHERCHAT_SERVER_DATA");
    if (root.isEmpty()) root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!QDir().mkpath(root)) return 1;
#ifdef CIPHERCHAT_SIGNAL_TEST
    SecureRouter router(QDir(root).filePath("directory.sqlite"));
#else
    Accounts accounts(QDir(root).filePath("accounts.sqlite"));
    if (!accounts.ready()) { fputs("Cannot open account storage\n",stderr); return 1; }
    Spool spool(QDir(root).filePath("spool.sqlite"));
    if (!spool.ready()) { fputs("Cannot open sealed message queue\n",stderr); return 1; }
    QTimer expiry;
    QObject::connect(&expiry,&QTimer::timeout,&app,[&spool]{spool.expire(QDateTime::currentSecsSinceEpoch());});
    expiry.start(60000);
    SecureRouter router(QDir(root).filePath("directory.sqlite"),&accounts,&spool);
#endif
    if (!router.ready()) { fputs("Cannot open device directory\n",stderr); return 1; }
    ChatServer server(&router);
#endif
    if (args.size() != 4 || !ok) {
        fputs("Usage: chat_server server.pem server.key port\n", stderr);
        return 1;
    }
    const auto reason = server.start(args[1], args[2], port);
    if (!reason.isEmpty()) {
        fprintf(stderr, "%s\n", qPrintable(reason));
        return 1;
    }
#ifdef CIPHERCHAT_LEGACY_TEST
    printf("TLS 1.3 local port %u | test messages, E2EE disabled\n", unsigned(server.port()));
#else
    printf("TLS 1.3 local port %u | Signal ciphertext routing\n",unsigned(server.port()));
#endif
    fflush(stdout);
    return app.exec();
}
