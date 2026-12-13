#include "directory.h"
#include "device.h"
#include <QTemporaryDir>
#include <QSqlQuery>
#include <QtTest>

class DirectoryTest : public QObject {
    Q_OBJECT
private slots:
    void rotation() {
        QTemporaryDir dir;
        CryptoEngine client(CryptoEngine::Role::Alice);
        const auto identity=client.identity().data;
        const auto owner=QUuid::createUuid(), peer=QUuid::createUuid(), request=QUuid::createUuid();
        Directory db(dir.filePath("public"));
        QVERIFY(db.bind(owner,1,identity));
        Device remote(dir.filePath("remote"));
        QVERIFY(db.bind(peer,1,remote.identity().data));
        const auto first=client.issue().data;
        QVERIFY(db.upload(owner,identity,first).isEmpty());
        QVERIFY(db.upload(owner,identity,client.issue().data).isEmpty());
        QCOMPARE(db.claim(owner,peer,request).data,first);
        // 模拟旧快照，仅把官方记录字段 5 的毫秒时间调整到八天前。
        auto legacy=QJsonDocument::fromJson(client.save().data).object();
        legacy.remove("retired");
        auto bytes=legacy["signed"].toArray();
        QVERIFY(bytes.size()>9 && bytes.at(bytes.size()-9).toInt()==41);
        auto birth=QDateTime::currentMSecsSinceEpoch()-8LL*86400000;
        for (int i=0;i<8;++i) bytes[bytes.size()-8+i]=int((birth>>(8*i))&255);
        legacy["signed"]=bytes;
        QVERIFY(client.restore(QJsonDocument(legacy).toJson()).ok());
        QVERIFY(client.maintain().ok());
        const auto path=dir.filePath("vault");
        {
            Vault vault(path);
            QVERIFY(vault.save(client.save().data)==Vault::Status::Ok);
        }
        CryptoEngine restarted(CryptoEngine::Role::Alice);
        Vault vault(path);
        QByteArray saved;
        QCOMPARE(vault.load(saved),Vault::Status::Ok);
        QVERIFY(restarted.restore(saved).ok());
        QCOMPARE(restarted.identity().data,identity);
        const auto fresh=restarted.issue().data;
        auto control=QSqlDatabase::addDatabase("QSQLITE","rotation");
        control.setDatabaseName(dir.filePath("public"));
        QVERIFY(control.open());
        QSqlQuery query(control);
        QVERIFY(query.exec("CREATE TRIGGER broken BEFORE INSERT ON bundles BEGIN SELECT RAISE(ABORT,'test'); END"));
        QCOMPARE(db.upload(owner,identity,fresh),"prekey_storage");
        QCOMPARE(db.available(owner),1);
        QCOMPARE(db.generation(owner),1);
        QVERIFY(query.exec("DROP TRIGGER broken"));
        QVERIFY(db.upload(owner,identity,fresh).isEmpty());
        QCOMPARE(db.available(owner),1);
        QCOMPARE(db.generation(owner),2);
        QVERIFY(db.contains(owner,identity,fresh));
        QCOMPARE(db.claim(owner,peer,request).error,"prekey_retired");
        QCOMPARE(db.claim(owner,peer,QUuid::createUuid()).data,fresh);
        QCOMPARE(db.available(owner),0);
        QVERIFY(!db.upload(owner,identity,first).isEmpty());
    }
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
