#include "accounts.h"
#include "messenger.h"
#include "secure.h"
#include "spool.h"
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

namespace {
struct Host {
    explicit Host(const QTemporaryDir &folder)
        : accounts(folder.filePath("accounts.sqlite")), spool(folder.filePath("spool.sqlite")),
          router(folder.filePath("directory.sqlite"),&accounts,&spool), server(&router) {}
    Accounts accounts;
    Spool spool;
    SecureRouter router;
    ChatServer server;
};
}

class OfflineTest : public QObject {
    Q_OBJECT
private slots:
    void ledger() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path=folder.filePath("spool.sqlite");
        const auto alice=QUuid::createUuid(), bob=QUuid::createUuid(), carol=QUuid::createUuid(), message=QUuid::createUuid();
        const QByteArray cipher="fixture-for-ledger";
        {
            Spool spool(path);
            QVERIFY(spool.ready());
            QCOMPARE(spool.save(alice,bob,message,cipher,10),QString());
            QCOMPARE(spool.save(alice,bob,message,cipher,11),QString());
            QCOMPARE(spool.save(alice,carol,message,cipher,11),"message_conflict");
            QCOMPARE(spool.save(alice,bob,message,cipher+"changed",11),"message_conflict");
            QVERIFY(spool.fetch(carol,11).isEmpty());
            QVERIFY(!spool.consume(carol,alice,message));
        }
        Spool spool(path);
        QCOMPARE(spool.fetch(bob,11).size(),1);
        QCOMPARE(spool.fetch(bob,11).first().cipher,cipher);
        QVERIFY(spool.consume(bob,alice,message));
        QCOMPARE(spool.save(alice,bob,message,cipher,12),QString());
        QVERIFY(spool.fetch(bob,12).isEmpty());
        for (int i=0; i<Spool::capacity; ++i)
            QCOMPARE(spool.save(alice,bob,QUuid::createUuid(),cipher,13),QString());
        QCOMPARE(spool.save(alice,bob,QUuid::createUuid(),cipher,13),"queue_full");
        QVERIFY(spool.expire(13+Spool::lifetime));
        QVERIFY(spool.fetch(bob,13+Spool::lifetime).isEmpty());
        QCOMPARE(spool.save(alice,bob,message,cipher,13+Spool::lifetime),QString());
    }

    void restart() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert=folder.filePath("cert"), ca=cert+"/ca.pem";
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        auto host=std::make_unique<Host>(folder);
        QVERIFY(host->accounts.ready() && host->spool.ready() && host->router.ready());
        QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        auto port=host->server.port();
        Messenger alice(folder.filePath("alice"),true), carol(folder.filePath("carol"));
        auto bob=std::make_unique<Messenger>(folder.filePath("bob"),true);
        QSignalSpy loginA(&alice,&Messenger::online), loginB(bob.get(),&Messenger::online), loginC(&carol,&Messenger::online);
        QSignalSpy listA(&alice,&Messenger::roster), denied(&carol,&Messenger::notice);
        QSignalSpy result(&alice,&Messenger::result), delivered(&alice,&Messenger::delivered), read(&alice,&Messenger::read);
        const QString password="offline-test-password", text="先离线，再恢复。offline-private-sample";
        alice.loginAccount("localhost",port,ca,"Alice","alice",password,true);
        bob->loginAccount("localhost",port,ca,"Bob","bob",password,true);
        carol.loginAccount("localhost",port,ca,"Carol","carol",password,true);
        QTRY_COMPARE(loginA.size(),1);
        QTRY_COMPARE(loginB.size(),1);
        QTRY_COMPARE(loginC.size(),1);
        QVERIFY(!listA.isEmpty() && listA.last().first().toJsonArray().isEmpty());
        const auto a=alice.address(), b=bob->address();
        alice.accountAction("contact",{{"to",b},{"action","request"}});
        QTRY_COMPARE(host->accounts.relations(QUuid(b)).value("requests").toArray().size(),1);
        bob->accountAction("contact",{{"to",a},{"action","accept"}});
        QTRY_COMPARE(listA.last().first().toJsonArray().size(),1);
        QTRY_VERIFY(alice.accept(b));
        QTRY_VERIFY(bob->accept(a));
        QCOMPARE(alice.trust(b),"unverified");
        QTRY_VERIFY(listA.last().first().toJsonArray().first().toObject().value("online").toBool());
        bob->logout();
        QTRY_VERIFY(!listA.last().first().toJsonArray().first().toObject().value("online").toBool());
        bob.reset();
        const auto id=alice.send(b,text);
        QTRY_COMPARE(result.size(),1);
        QCOMPARE(result.first().at(0).toString(),id);
        QVERIFY(result.first().at(1).toBool());
        QCOMPARE(result.first().at(2).toString(),"queued");
        QVERIFY(alice.pendingMessages().contains(id));
        QVERIFY(delivered.isEmpty());
        const auto queued=host->spool.fetch(QUuid(b),QDateTime::currentSecsSinceEpoch());
        QCOMPARE(queued.size(),1);
        QVERIFY(!queued.first().cipher.contains(text.toUtf8()));
        QFile raw(folder.filePath("spool.sqlite"));
        QVERIFY(raw.open(QIODevice::ReadOnly));
        QVERIFY(!raw.readAll().contains(text.toUtf8()));
        raw.close();
        carol.accountAction("consume",{{"from",a},{"id",id}});
        QTRY_COMPARE(denied.size(),1);
        QCOMPARE(denied.first().first().toString(),"invalid_consume");
        carol.logout();
        QTRY_VERIFY(host->spool.fetch(QUuid(carol.address()),QDateTime::currentSecsSinceEpoch()).isEmpty());
        host.reset();
        host=std::make_unique<Host>(folder);
        QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",port),QString());
        QCOMPARE(host->spool.fetch(QUuid(b),QDateTime::currentSecsSinceEpoch()).first().cipher,queued.first().cipher);
        bob=std::make_unique<Messenger>(folder.filePath("bob"),true);
        QSignalSpy received(bob.get(),&Messenger::received);
        bob->loginAccount("localhost",port,ca,{},"bob",password,false);
        QTRY_COMPARE(received.size(),1);
        QCOMPARE(received.first().at(0).toString(),a);
        QCOMPARE(received.first().at(1).toString(),text);
        QTRY_COMPARE(delivered.size(),1);
        QCOMPARE(delivered.first().first().toString(),id);
        QVERIFY(!alice.pendingMessages().contains(id));
        QTRY_VERIFY(host->spool.fetch(QUuid(b),QDateTime::currentSecsSinceEpoch()).isEmpty());
    }
};
QTEST_GUILESS_MAIN(OfflineTest)
#include "offline.moc"
        QTRY_COMPARE(loginA.size(),2);
        QCOMPARE(alice.historyPage(b,0).value("rows").toList().first().toMap().value("body").toString(),text);
        QCOMPARE(bob->historyPage(a,0).value("rows").toList().first().toMap().value("body").toString(),text);
        QVERIFY(read.isEmpty());
        bob->historySeen(a);
        QTRY_COMPARE(read.size(),1);
        QCOMPARE(read.first().first().toString(),id);
        QCOMPARE(alice.historyPage(b,0).value("rows").toList().first().toMap().value("progress").toInt(),3);
        bob->historySeen(a);
        QTRY_VERIFY(host->spool.fetch(QUuid(a),QDateTime::currentSecsSinceEpoch()).isEmpty());
        QCOMPARE(read.size(),1);
        alice.send(b,"引用前一条",{},id);
        QTRY_COMPARE(received.size(),2);
        QCOMPARE(bob->historyPage(a,0).value("rows").toList().last().toMap().value("reply").toString(),id);
