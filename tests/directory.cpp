#include "directory.h"
#include "device.h"
#include <QTemporaryDir>
#include <QSqlQuery>
#include <QtTest>

class DirectoryTest : public QObject {
    Q_OBJECT
private slots:
    void atomicUpload() {
        QTemporaryDir dir;
        Device device(dir.filePath("state"));
        const auto addr=device.address();
        const auto key=device.identity().data;
        const auto path=dir.filePath("db");
        Directory db(path);
        QVERIFY(db.bind(addr.account,addr.device,key));
        const auto first=device.issue(), second=device.issue();
        QVERIFY(first.ok() && second.ok());
        QVERIFY(db.upload(addr.account,key,first.data).isEmpty());
        auto control=QSqlDatabase::addDatabase("QSQLITE","atomicUpload");
        control.setDatabaseName(path);
        QVERIFY(control.open());
        QSqlQuery query(control);
        QVERIFY(query.exec("CREATE TRIGGER broken BEFORE UPDATE ON epochs BEGIN SELECT RAISE(ABORT,'injected'); END"));
        QCOMPARE(db.upload(addr.account,key,second.data),"prekey_storage");
        QCOMPARE(db.available(addr.account),1);
        QVERIFY(query.exec("DROP TRIGGER broken"));
        QVERIFY(db.upload(addr.account,key,second.data).isEmpty());
        QCOMPARE(db.available(addr.account),2);
        QCOMPARE(db.generation(addr.account),1);
        QVERIFY(db.contains(addr.account,key,second.data));
        QVERIFY(!db.contains(addr.account,key,second.data+" "));
        QVERIFY(!db.contains(QUuid::createUuid(),key,second.data));
        QCOMPARE(db.upload(addr.account,key,first.data),"prekey_upload_rejected");
    }
    void distribution() {
        QTemporaryDir dir;
        Device a(dir.filePath("a")), b(dir.filePath("b")), c(dir.filePath("c"));
        const auto alice = a.address(), bob = b.address(), carol = c.address();
        const auto path = dir.filePath("public.db");
        const auto first = a.issue(), second = a.issue();
        QVERIFY(first.ok() && second.ok());
        const auto request = QUuid::createUuid();
        QByteArray claimed;
        const auto key=a.identity().data;
        {
            Directory db(path);
            QVERIFY(db.ready());
            QVERIFY(db.bind(alice.account, alice.device, a.identity().data));
            QVERIFY(db.bind(bob.account, bob.device, b.identity().data));
            QVERIFY(db.bind(carol.account, carol.device, c.identity().data));
            QVERIFY(!db.bind(alice.account, alice.device, c.identity().data));
            QVERIFY(!db.upload(bob.account, b.identity().data, first.data).isEmpty());
            QCOMPARE(db.upload(alice.account,key,first.data),QString());
            QVERIFY(!db.upload(alice.account,key,first.data).isEmpty());
            QCOMPARE(db.upload(alice.account,key,second.data),QString());
            const auto result=db.claim(alice.account,bob.account,request);
            QCOMPARE(result.error,QString());
            claimed = result.data;
            QVERIFY(!claimed.isEmpty());
            QVERIFY(b.trust(alice, a.identity().data).ok());
            QVERIFY(b.establish(alice, claimed).ok());
        }
        Directory db(path);
        QCOMPARE(db.claim(alice.account, bob.account, request).data, claimed);
        const auto other = db.claim(alice.account, carol.account, request).data;
        QVERIFY(!other.isEmpty() && other != claimed);
        QCOMPARE(db.claim(alice.account,bob.account,QUuid::createUuid()).error,"no_prekey");
    }
};
QTEST_GUILESS_MAIN(DirectoryTest)
#include "directory.moc"
