#include "network.h"
#include <cstdio>
#ifndef CIPHERCHAT_LEGACY_TEST
#include "secure.h"
#include "accounts.h"
#include "spool.h"
#include "groupledger.h"
#include "blobstore.h"
#endif

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    bool ok = false;
    auto port = args.value(3).toUShort(&ok);
    QHostAddress address(QHostAddress::LocalHost);
#if !defined(CIPHERCHAT_LEGACY_TEST) && !defined(CIPHERCHAT_SIGNAL_TEST)
    if (qEnvironmentVariableIsSet("CIPHERCHAT_BIND")) {
        const auto ip=qEnvironmentVariable("CIPHERCHAT_BIND");
        if (!address.setAddress(ip) || address.protocol()!=QAbstractSocket::IPv4Protocol ||
            address.toString()!=ip || address==QHostAddress::AnyIPv4 ||
            address==QHostAddress::Broadcast || address.isMulticast()) {
            fputs("Invalid CIPHERCHAT_BIND: expected one IPv4 interface address\n",stderr);
            return 1;
        }
    }
#endif
#ifdef CIPHERCHAT_LEGACY_TEST
    ChatServer server;
#else
    QString root = qEnvironmentVariable("CIPHERCHAT_SERVER_DATA");
    if (root.isEmpty()) root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!QDir().mkpath(root)) return 1;
#ifdef CIPHERCHAT_SIGNAL_TEST
    SecureRouter router(QDir(root).filePath("directory.sqlite"));
#else
    const auto path=QDir(root).filePath("accounts.sqlite");
    Accounts accounts(path);
    if (!accounts.ready()) { fputs("Cannot open account storage\n",stderr); return 1; }
    if (args.size()==3 && args[1]=="--issue-recovery") {
        const auto code=accounts.recovery(args[2]);
        if (code.isEmpty()) { fputs("Cannot issue recovery code\n",stderr); return 1; }
        puts(code.toBase64().constData());
        return 0;
    }
    Spool spool(path);
    if (!spool.ready()) { fputs("Cannot open sealed message queue\n",stderr); return 1; }
    GroupLedger groups(path);
    if (!groups.ready()) { fputs("Cannot open group membership storage\n",stderr); return 1; }
    BlobStore blobs(root);
    if (!blobs.ready()) { fputs("Cannot open attachment storage\n",stderr); return 1; }
    SecureRouter router(path,&accounts,&spool,&groups,&blobs);
    QTimer expiry;
    QObject::connect(&expiry,&QTimer::timeout,&app,[&router]{
        if (!router.sweep(QDateTime::currentSecsSinceEpoch())) fputs("Cannot expire sealed queue\n",stderr);
    });
    expiry.start(60000);
#endif
    if (!router.ready()) { fputs("Cannot open device directory\n",stderr); return 1; }
    ChatServer server(&router);
#endif
    if (args.size() != 4 || !ok) {
        fputs("Usage: chat_server server.pem server.key port\n", stderr);
        return 1;
    }
    const auto reason = server.start(args[1], args[2], port, address);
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
