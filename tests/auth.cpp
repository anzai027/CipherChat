#include "accounts.h"
#include "messenger.h"
#include "secure.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class AuthTest : public QObject {
    Q_OBJECT
private slots:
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

        alice.loginAccount("localhost",server.port(),root,"LocalAlice","alice",password,true);
        QTRY_COMPARE(signedIn.size(),1);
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
            other.loginAccount("localhost",server.port(),root,{},"unknown_user",password,false);
            QTRY_COMPARE(denied.size(),1);
            QCOMPARE(denied.takeFirst().first().toString(),i==5 ? "login_rate_limited" : "invalid_credentials");
        }
    }
};
QTEST_GUILESS_MAIN(AuthTest)
#include "auth.moc"
