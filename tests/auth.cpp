#include "accounts.h"
#include "spool.h"
#include "messenger.h"
#include "secure.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class AuthTest : public QObject {
    Q_OBJECT
private slots:
    void contention() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert=folder.filePath("cert");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        const auto ca=cert+"/ca.pem";
        const auto path=folder.filePath("state.sqlite");
        Accounts accounts(path);
        Spool spool(path);
        SecureRouter router(path,&accounts,&spool);
        ChatServer server(&router);
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString{});
        Messenger a(folder.filePath("a"),true), b(folder.filePath("b"),true);
        QSignalSpy first(&a,&Messenger::online), second(&b,&Messenger::online);
        QSignalSpy received(&b,&Messenger::receivedMessage), delivered(&a,&Messenger::delivered);
        const auto password=QUuid::createUuid().toString();
        const auto text=QUuid::createUuid().toString();
        a.loginAccount("127.0.0.1",server.port(),ca,"Alice","alice",password,true);
        b.loginAccount("127.0.0.1",server.port(),ca,"Bob","bob",password,true);
        QTRY_COMPARE(first.size(),1);
        QTRY_COMPARE(second.size(),1);
        a.accountAction("contact",{{"to",b.address()},{"action","request"}});
        QTRY_COMPARE(accounts.relations(QUuid(b.address())).value("requests").toArray().size(),1);
        b.accountAction("contact",{{"to",a.address()},{"action","accept"}});
        QTRY_VERIFY(a.accept(b.address()));
        QTRY_VERIFY(b.accept(a.address()));
        QVERIFY(a.verify(b.address(),b.number(a.address())));
        QVERIFY(b.verify(a.address(),a.number(b.address())));
        int limited=0, invalid=0;
        std::vector<std::unique_ptr<Messenger>> clients;
        for (int i=0;i<9;++i) {
            auto &client=clients.emplace_back(std::make_unique<Messenger>(folder.filePath("bad"+QString::number(i))));
            connect(client.get(),&Messenger::stopped,this,[&](const QString &why){
                if (why=="login_rate_limited") ++limited;
                if (why=="invalid_credentials") ++invalid;
            });
            client->loginAccount("127.0.0.1",server.port(),ca,{},"unknown",password,false);
        }
        QElapsedTimer time;
        time.start();
        QVERIFY(!a.send(b.address(),text).isEmpty());
        QTRY_COMPARE(received.size(),1);
        QVERIFY(received.first().at(2).toString()==text);
        QTRY_COMPARE(delivered.size(),1);
        const auto elapsed=time.elapsed();
        QTRY_COMPARE(limited+invalid,9);
        QVERIFY(limited>=4 && invalid>0);
        int files=0;
        QDirIterator it(folder.path(),QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile file(it.next());
            if (file.fileName().startsWith(cert+"/") || file.fileName().endsWith(".lock")) continue;
            QVERIFY(file.open(QIODevice::ReadOnly));
            const auto bytes=file.readAll();
            for (const auto &value:{text,password}) {
                QVERIFY(!bytes.contains(value.toUtf8()));
                QVERIFY(!bytes.contains(QByteArray(reinterpret_cast<const char *>(value.utf16()),value.size()*2)));
            }
            ++files;
        }
        QVERIFY(files>=5);
        qInfo()<<"chat_receipt_ms"<<elapsed<<"limited"<<limited<<"invalid"<<invalid<<"files_scanned"<<files;
    }

    void authenticate() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert = folder.filePath("certs");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
                                   {qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        const auto root = cert+"/ca.pem";
        Accounts accounts(folder.filePath("accounts.sqlite"));
        SecureRouter router(folder.filePath("directory.sqlite"),&accounts);
        ChatServer server(&router);
        QVERIFY(accounts.ready() && router.ready());
        QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        Messenger alice(folder.filePath("alice")), other(folder.filePath("other"));
        QSignalSpy signedIn(&alice,&Messenger::signedIn), notices(&alice,&Messenger::notice);
        QSignalSpy stopped(&alice,&Messenger::stopped), denied(&other,&Messenger::stopped);
        const QString password = "test-account-first-secret", changed = "test-account-second-secret";

        QTimer pulse;
        QElapsedTimer clock;
        qint64 worst=0;
        connect(&pulse,&QTimer::timeout,this,[&]{ worst=qMax(worst,clock.restart()); });
        clock.start();
        pulse.start(5);
        alice.loginAccount("localhost",server.port(),root,"LocalAlice","alice",password,true);
        QTRY_COMPARE(signedIn.size(),1);
        qInfo()<<"register_loop_gap_ms"<<qMax(worst,clock.restart());
        worst=0;
        const auto profile = signedIn.first().first().toJsonObject();
        QCOMPARE(profile.value("account").toString(),alice.address());
        QVERIFY(QFile::copy(folder.filePath("alice"),folder.filePath("clone")));
        Messenger clone(folder.filePath("clone"));
        QSignalSpy duplicate(&clone,&Messenger::stopped);
        clone.loginAccount("localhost",server.port(),root,{},"alice",password,false);
        QTRY_COMPARE(duplicate.size(),1);
        QCOMPARE(duplicate.first().first().toString(),"identity_conflict");
        other.login("localhost",server.port(),root,"Legacy");
        QTRY_COMPARE(denied.size(),1);
        QCOMPARE(denied.takeFirst().first().toString(),"authentication_required");
        other.loginAccount("localhost",server.port(),root,{},"alice",password,false);
        QTRY_COMPARE(denied.size(),1);
        QCOMPARE(denied.takeFirst().first().toString(),"account_device_conflict");

        alice.changePassword(password,changed);
        QTRY_VERIFY(std::any_of(notices.cbegin(),notices.cend(),[](const auto &row) {
            return row.first().toString()=="password_changed";
        }));
        alice.logout();
        QTRY_COMPARE(stopped.size(),1);
        alice.loginAccount("localhost",server.port(),root,{},"alice",password,false);
        QTRY_COMPARE(stopped.size(),2);
        QCOMPARE(stopped.last().first().toString(),"invalid_credentials");
        alice.loginAccount("localhost",server.port(),root,{},"alice",changed,false);
        QTRY_COMPARE(signedIn.size(),2);
        QCOMPARE(signedIn.last().first().toJsonObject(),profile);
        QTest::qWait(1000);
        for (int i=0;i<6;++i) {
            worst=0;
            clock.restart();
            other.loginAccount("localhost",server.port(),root,{},"unknown_user",password,false);
            QTRY_COMPARE(denied.size(),1);
            qInfo()<<"login_loop_gap_ms"<<qMax(worst,clock.restart());
            QCOMPARE(denied.takeFirst().first().toString(),i==5 ? "login_rate_limited" : "invalid_credentials");
        }
    }
};
QTEST_GUILESS_MAIN(AuthTest)
#include "auth.moc"
