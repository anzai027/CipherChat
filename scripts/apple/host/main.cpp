#include "accounts.h"
#include "blobstore.h"
#include "groupledger.h"
#include "secure.h"
#include "spool.h"
#include <QCoreApplication>
#include <QDir>
#include <QSqlDatabase>
#include <QtPlugin>
#include <cstdio>

Q_IMPORT_PLUGIN(QTlsBackendOpenSSL)

// 只在测试进程的回环地址和随机端口监听。
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if (argc!=2 || !QSqlDatabase::isDriverAvailable("QSQLITE")) return 2;
    if (QSslSocket::activeBackend()!="openssl" && !QSslSocket::setActiveBackend("openssl")) return 3;
    if (!QSslSocket::supportsSsl() || !QSslSocket::isProtocolSupported(QSsl::TlsV1_3,"openssl")) return 4;
    const auto cert=app.arguments().at(1);
    const auto root=cert+"/service";
    if (!QDir().mkdir(root)) return 5;
    const auto path=root+"/accounts.sqlite";
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger groups(path);
    BlobStore blobs(root);
    SecureRouter router(path,&accounts,&spool,&groups,&blobs);
    if (!accounts.ready() || !spool.ready() || !groups.ready() || !blobs.ready() || !router.ready()) return 6;
    ChatServer server(&router);
    if (!server.start(cert+"/server.pem",cert+"/server.key",0,QHostAddress::LocalHost).isEmpty()) return 7;
    std::printf("%u\n",unsigned(server.port()));
    std::fflush(stdout);
    return app.exec();
}
