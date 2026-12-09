#include "accounts.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class AccountsTest : public QObject {
    Q_OBJECT
private slots:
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
