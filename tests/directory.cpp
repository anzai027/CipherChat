#include "directory.h"
#include "device.h"
#include <QTemporaryDir>
#include <QtTest>

class DirectoryTest : public QObject {
    Q_OBJECT
private slots:
    void distribution() {
        QTemporaryDir dir;
        Device a(dir.filePath("a")), b(dir.filePath("b")), c(dir.filePath("c"));
        const auto alice = a.address(), bob = b.address(), carol = c.address();
        const auto path = dir.filePath("public.db");
        const auto first = a.issue(), second = a.issue();
        QVERIFY(first.ok() && second.ok());
        const auto request = QUuid::createUuid();
        QByteArray claimed;
        {
            Directory db(path);
            QVERIFY(db.ready());
            QVERIFY(db.bind(alice.account, alice.device, a.identity().data));
            QVERIFY(db.bind(bob.account, bob.device, b.identity().data));
            QVERIFY(db.bind(carol.account, carol.device, c.identity().data));
            QVERIFY(!db.bind(alice.account, alice.device, c.identity().data));
            QVERIFY(!db.upload(bob.account, first.data));
            QVERIFY(db.upload(alice.account, first.data));
            QVERIFY(!db.upload(alice.account, first.data));
            QVERIFY(db.upload(alice.account, second.data));
            claimed = db.claim(alice.account, bob.account, request);
            QVERIFY(!claimed.isEmpty());
            QVERIFY(b.trust(alice, a.identity().data).ok());
            QVERIFY(b.establish(alice, claimed).ok());
        }
        Directory db(path);
        QCOMPARE(db.claim(alice.account, bob.account, request), claimed);
        const auto other = db.claim(alice.account, carol.account, request);
        QVERIFY(!other.isEmpty() && other != claimed);
        QVERIFY(db.claim(alice.account, bob.account, QUuid::createUuid()).isEmpty());
    }
};
QTEST_GUILESS_MAIN(DirectoryTest)
#include "directory.moc"
