#include "accounts.h"
#include "blobstore.h"
#include "groupledger.h"
#include "secure.h"
#include "probe.h"
#include "spool.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QTimer>
#include <QSqlDatabase>
#include <QtPlugin>
#include <cstdio>

Q_IMPORT_PLUGIN(QTlsBackendOpenSSL)

// 只在测试进程的回环地址和随机端口监听。
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    // 只动态加载 SQLite，避免桌面套件再次加载同名 TLS 插件。
    QCoreApplication::setLibraryPaths({app.applicationDirPath()+"/providers"});
    if (argc!=2 || !QSqlDatabase::isDriverAvailable("QSQLITE")) return 2;
    const auto backends=QSslSocket::availableBackends();
    std::fprintf(stderr,"TLS providers=%d openssl=%d\n",int(backends.size()),int(backends.count("openssl")));
    if (backends.count("openssl")!=1) return 3;
    if (QSslSocket::activeBackend()!="openssl" && !QSslSocket::setActiveBackend("openssl")) return 3;
    if (!QSslSocket::supportsSsl() || !QSslSocket::isProtocolSupported(QSsl::TlsV1_3,"openssl")) return 4;
    std::fprintf(stderr,"Linked backend %s\n",qPrintable(QSslSocket::sslLibraryVersionString()));
    const auto cert=app.arguments().at(1);
    if (QSslCertificate::fromPath(cert+"/server.pem").size()!=1) return 8;
    const auto root=cert+"/service";
    if (!QDir().mkdir(root)) return 5;
    const auto path=root+"/accounts.sqlite";
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger groups(path);
    BlobStore blobs(root);
    SecureRouter router(path,&accounts,&spool,&groups,&blobs);
    if (!accounts.ready()) return 10;
    if (!spool.ready()) return 11;
    if (!groups.ready()) return 12;
    if (!blobs.ready()) return 13;
    if (!router.ready()) return 14;
    ChatServer server(&router);
    if (!server.start(cert+"/server.pem",cert+"/server.key",0,QHostAddress::LocalHost).isEmpty()) return 7;
    // 只输出独立实验服务的耗时，不输出账号、会话或凭据。
    probe::sink=[](const char *name,const Device::Group &,const QUuid &,const QUuid &,qint64 value) {
        const auto key=QByteArrayView(name);
        if (key=="auth.queue_us" || key=="auth.hash_us" || key=="auth.dispatch_us")
            std::fprintf(stderr,"Service %s %.3f ms\n",name,double(value)/1000);
    };
    QElapsedTimer clock;
    clock.start();
    QTimer pulse;
    QObject::connect(&pulse,&QTimer::timeout,&app,[&clock] {
        const auto gap=clock.restart();
        if (gap>2000) std::fprintf(stderr,"Service callback gap %lld ms\n",static_cast<long long>(gap));
    });
    pulse.start(1000);
    std::printf("%u\n",unsigned(server.port()));
    std::fflush(stdout);
    return app.exec();
}
