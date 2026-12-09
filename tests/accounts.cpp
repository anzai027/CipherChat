#include "accounts.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class AccountsTest : public QObject {
    Q_OBJECT
private slots:
    void contacts() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path=folder.filePath("accounts.sqlite");
        const auto alice=QUuid::createUuid(), bob=QUuid::createUuid(), carol=QUuid::createUuid();
        {
            Accounts accounts(path);
            QVERIFY(accounts.ready());
            QCOMPARE(accounts.enroll(alice,1,QByteArray(33,'a'),"alice","Alice","alice-test-password"),QString());
            QCOMPARE(accounts.enroll(bob,2,QByteArray(33,'b'),"bob","Bob","bob-test-password"),QString());
            QCOMPARE(accounts.enroll(carol,3,QByteArray(33,'c'),"carol","Carol","carol-test-password"),QString());
            QCOMPARE(accounts.update(bob,"Bob","🌿","本机测试"),QString());
            const auto found=accounts.search(alice,"BOB");
            QCOMPARE(found.value("account").toString(),bob.toString(QUuid::WithoutBraces));
            QCOMPARE(found.value("bio").toString(),"本机测试");
            QVERIFY(!found.contains("key"));
            QCOMPARE(accounts.relate(alice,bob,"request"),QString());
            QCOMPARE(accounts.relate(alice,bob,"accept"),"contact_unavailable");
            QCOMPARE(accounts.relate(carol,bob,"accept"),"contact_unavailable");
            QCOMPARE(accounts.relate(bob,alice,"reject"),QString());
            QVERIFY(accounts.relations(alice).value("requests").toArray().isEmpty());
            QCOMPARE(accounts.relate(alice,bob,"request"),QString());
            QVERIFY(accounts.relations(bob).value("requests").toArray().first().toObject().value("incoming").toBool());
            QCOMPARE(accounts.relate(bob,alice,"accept"),QString());
            QVERIFY(accounts.friends(alice,bob));
        }
        Accounts restored(path);
        QVERIFY(restored.friends(bob,alice));
        QCOMPARE(restored.relate(bob,alice,"remove"),QString());
        QVERIFY(!restored.friends(bob,alice));
        QCOMPARE(restored.relate(alice,bob,"request"),QString());
        QCOMPARE(restored.relate(bob,alice,"accept"),QString());
        QCOMPARE(restored.relate(bob,alice,"block"),QString());
        QVERIFY(!restored.friends(bob,alice));
        QVERIFY(restored.search(alice,"bob").isEmpty());
        QCOMPARE(restored.relate(alice,bob,"request"),"contact_unavailable");
        QCOMPARE(restored.relate(alice,bob,"unblock"),"contact_unavailable");
        QCOMPARE(restored.relate(bob,alice,"unblock"),QString());
        QVERIFY(!restored.search(alice,"bob").isEmpty());
    }
    void lifecycle() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path = folder.filePath("accounts.sqlite");
        const auto id = QUuid::createUuid(), other = QUuid::createUuid();
        const QByteArray key(33, 'a'), replacement(33, 'b');
        const QByteArray first = "temporary-test-password", second = "different-test-password";
        {
            Accounts accounts(path);
            QVERIFY(accounts.ready());
            QCOMPARE(accounts.enroll(id, 1, key, "Alice_1", "Alice", first), QString());
            QCOMPARE(accounts.enroll(other, 2, replacement, "ALICE_1", "Other", second), "registration_unavailable");
            QCOMPARE(accounts.login(id, 1, key, "ALICE_1", second), "invalid_credentials");
            QCOMPARE(accounts.login(other, 1, replacement, "Alice_1", first), "account_device_conflict");
            QCOMPARE(accounts.change(id, second, first), "invalid_credentials");
            QCOMPARE(accounts.change(id, first, second), QString());
        }
        Accounts restored(path);
        QVERIFY(restored.ready());
        QCOMPARE(restored.login(id, 1, key, "alice_1", first), "invalid_credentials");
        QCOMPARE(restored.login(id, 1, key, "alice_1", second), QString());
        QCOMPARE(restored.profile(id).value("key").toString(), QString::fromLatin1(key.toBase64()));
        QCOMPARE(restored.profile(id).value("account").toString(), id.toString(QUuid::WithoutBraces));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto raw = file.readAll();
        QVERIFY(raw.contains("$argon2id$v=19$m=65536,t=3,p=1$"));
        QVERIFY(!raw.contains(first) && !raw.contains(second));
    }
};
QTEST_GUILESS_MAIN(AccountsTest)
#include "accounts.moc"
