#include "accounts.h"
#include "messenger.h"
#include "secure.h"
#include "spool.h"
#include <QTemporaryDir>
#include <QSqlQuery>
#include <QtTest>
#include <cstdio>
#include <memory>

namespace {
struct Host {
    explicit Host(const QTemporaryDir &folder,bool shared=false)
        : accounts(folder.filePath("accounts.sqlite")), spool(folder.filePath(shared ? "accounts.sqlite" : "spool.sqlite")),
          router(folder.filePath(shared ? "accounts.sqlite" : "directory.sqlite"),&accounts,&spool), server(&router) {}
    Accounts accounts;
    Spool spool;
    SecureRouter router;
    ChatServer server;
};
}

class OfflineTest : public QObject {
    Q_OBJECT
private slots:
    void traffic() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert=folder.filePath("cert"), ca=cert+"/ca.pem";
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        Host host(folder,true);
        QCOMPARE(host.server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        const auto port=host.server.port();
        Messenger alice(folder.filePath("alice"),true), bob(folder.filePath("bob"),true);
        QSignalSpy a(&alice,&Messenger::online), b(&bob,&Messenger::online);
        QSignalSpy inA(&alice,&Messenger::received), inB(&bob,&Messenger::received);
        QSignalSpy doneA(&alice,&Messenger::delivered), doneB(&bob,&Messenger::delivered);
        QSignalSpy readA(&alice,&Messenger::read), readB(&bob,&Messenger::read);
        const QString password="traffic-test-password";
        alice.loginAccount("localhost",port,ca,"Alice","alice",password,true);
        bob.loginAccount("localhost",port,ca,"Bob","bob",password,true);
        QTRY_COMPARE(a.size(),1);
        QTRY_COMPARE(b.size(),1);
        const auto x=alice.address(), y=bob.address();
        alice.accountAction("contact",{{"to",y},{"action","request"}});
        QTRY_COMPARE(host.accounts.relations(QUuid(y)).value("requests").toArray().size(),1);
        bob.accountAction("contact",{{"to",x},{"action","accept"}});
        QTRY_VERIFY(alice.accept(y));
        QTRY_VERIFY(bob.accept(x));
        alice.send(y,"warmup");
        QTRY_COMPARE(doneA.size(),1);
        QTRY_COMPARE(inB.size(),1);
        bob.historySeen(x);
        QTRY_COMPARE(readA.size(),1);
        doneA.clear(); inB.clear(); readA.clear();
        auto body=[](QString prefix,int i) { return prefix+QString("%1").arg(i,3,10,QChar('0'))+QString(1020,QChar('x')); };
        QElapsedTimer timer; timer.start();
        for (int wave=0; wave<3; ++wave) {
            for (int i=wave*16;i<(wave+1)*16;++i) {
                alice.send(y,body("a",i));
                bob.send(x,body("b",i));
            }
            QTRY_COMPARE_WITH_TIMEOUT(doneA.size(),(wave+1)*16,30000);
            QTRY_COMPARE_WITH_TIMEOUT(doneB.size(),(wave+1)*16,30000);
        }
        QCOMPARE(inA.size(),48); QCOMPARE(inB.size(),48);
        for (int i=0;i<48;++i) {
            QCOMPARE(inA.at(i).at(1).toString(),body("b",i));
            QCOMPARE(inB.at(i).at(1).toString(),body("a",i));
        }
        std::fprintf(stderr,"cipherchat-traffic messages=96 body_bytes=1024 elapsed_ms=%lld\n",
                     static_cast<long long>(timer.elapsed()));
        alice.historySeen(y); bob.historySeen(x);
        QTRY_COMPARE_WITH_TIMEOUT(readA.size(),48,30000);
        QTRY_COMPARE_WITH_TIMEOUT(readB.size(),48,30000);
        QVERIFY(alice.pendingMessages().isEmpty() && bob.pendingMessages().isEmpty());
    }

    void recovery() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert=folder.filePath("cert"), ca=cert+"/ca.pem";
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        Host host(folder,true);
        QVERIFY(host.accounts.ready() && host.spool.ready() && host.router.ready());
        QCOMPARE(host.server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        const auto port=host.server.port();
        Messenger alice(folder.filePath("alice"),true), bob(folder.filePath("bob"),true);
        Messenger replacement(folder.filePath("replacement"),true), stranger(folder.filePath("stranger"));
        QSignalSpy a(&alice,&Messenger::online), b(&bob,&Messenger::online), ready(&replacement,&Messenger::online);
        QSignalSpy stopped(&bob,&Messenger::stopped), denied(&stranger,&Messenger::stopped);
        QSignalSpy roster(&alice,&Messenger::roster), result(&alice,&Messenger::result);
        const QString password="test-recovery-password";
        alice.loginAccount("localhost",port,ca,"Alice","alice",password,true);
        bob.loginAccount("localhost",port,ca,"Bob","bob",password,true);
        QTRY_COMPARE(a.size(),1);
        QTRY_COMPARE(b.size(),1);
        const auto peer=bob.address(), owner=alice.address();
        alice.accountAction("contact",{{"to",peer},{"action","request"}});
        QTRY_COMPARE(host.accounts.relations(QUuid(peer)).value("requests").toArray().size(),1);
        bob.accountAction("contact",{{"to",owner},{"action","accept"}});
        QTRY_VERIFY(alice.accept(peer));
        QTRY_VERIFY(bob.accept(owner));
        const auto number=alice.number(peer);
        QVERIFY(alice.verify(peer,number));
        bob.logout();
        QTRY_COMPARE(stopped.size(),1);
        QTRY_VERIFY(!roster.last().first().toJsonArray().first().toObject().value("online").toBool());
        const auto old=alice.send(peer,"此密文属于旧设备");
        QTRY_COMPARE(result.size(),1);
        QCOMPARE(result.first().at(2).toString(),"queued");
        const auto ticket=host.accounts.recovery("bob");
        QCOMPARE(ticket.size(),24);
        const auto original=host.accounts.profile(QUuid(peer));
        const auto other=QByteArray::fromBase64(host.accounts.profile(QUuid(owner)).value("key").toString().toLatin1());
        QVERIFY(QFile::copy(folder.filePath("alice"),folder.filePath("copy")));
        Device copy(folder.filePath("copy"));
        QCOMPARE(copy.identity().data,other);
        const auto first=copy.issue(), second=copy.issue();
        QVERIFY(first.ok() && second.ok());
        QCOMPARE(host.accounts.replace(QUuid(peer),2,other,ticket,{first.data,second.data}),"recovery_storage");
        QCOMPARE(host.accounts.profile(QUuid(peer)),original);
        QCOMPARE(host.spool.fetch(QUuid(peer),QDateTime::currentSecsSinceEpoch()).size(),1);
        const auto code=QString::fromLatin1(ticket.toBase64());
        stranger.recoverAccount("localhost",port,ca,"bob","wrong-test-password",code);
        QTRY_COMPARE(denied.size(),1);
        QCOMPARE(denied.first().first().toString(),"invalid_recovery");
        replacement.recoverAccount("localhost",port,ca,"bob",password,code);
        QTRY_COMPARE(ready.size(),1);
        QCOMPARE(replacement.address(),peer);
        QVERIFY(host.accounts.profile(QUuid(peer)).value("key")!=original.value("key"));
        QVERIFY(host.spool.fetch(QUuid(peer),QDateTime::currentSecsSinceEpoch()).isEmpty());
        QTRY_COMPARE(alice.trust(peer),"changed");
        QVERIFY(!alice.accept(peer));
        const auto blocked=alice.send(peer,"此操作应停发");
        QTRY_COMPARE(result.size(),2);
        QCOMPARE(result.last().first().toString(),blocked);
        QVERIFY(!result.last().at(1).toBool());
        QVERIFY(alice.pendingMessages().contains(old));
        QVERIFY(alice.replace(peer));
        QVERIFY(!alice.pendingMessages().contains(old));
        QTRY_VERIFY(replacement.accept(owner));
        QCOMPARE(alice.trust(peer),"unverified");
        QCOMPARE(alice.number(peer),replacement.number(owner));
        QVERIFY(alice.number(peer)!=number);
        QSignalSpy received(&replacement,&Messenger::received);
        alice.send(peer,"更换后的第一条消息");
        QTRY_COMPARE(received.size(),1);
        QTest::qWait(1000);
        bob.loginAccount("localhost",port,ca,{},"bob",password,false);
        QTRY_COMPARE(stopped.size(),2);
        QCOMPARE(stopped.last().first().toString(),"account_device_conflict");
        stranger.recoverAccount("localhost",port,ca,"bob",password,code);
        QTRY_COMPARE(denied.size(),2);
        QCOMPARE(denied.last().first().toString(),"invalid_recovery");
    }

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
        const auto locked=QUuid::createUuid();
        {
            auto db=QSqlDatabase::addDatabase("QSQLITE","spool-test-lock");
            db.setDatabaseName(path);
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec("BEGIN EXCLUSIVE"));
            QCOMPARE(spool.save(alice,bob,locked,cipher,14+Spool::lifetime),"spool_storage");
            QVERIFY(query.exec("ROLLBACK"));
        }
        QSqlDatabase::removeDatabase("spool-test-lock");
        QCOMPARE(spool.fetch(bob,14+Spool::lifetime).size(),1);
        QCOMPARE(spool.save(alice,bob,locked,cipher,14+Spool::lifetime),QString());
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
        QTRY_COMPARE(loginA.size(),2);
        QTRY_COMPARE(received.size(),1);
        QCOMPARE(received.first().at(0).toString(),a);
        QCOMPARE(received.first().at(1).toString(),text);
        QTRY_COMPARE(delivered.size(),1);
        QCOMPARE(delivered.first().first().toString(),id);
        QVERIFY(!alice.pendingMessages().contains(id));
        QTRY_VERIFY(host->spool.fetch(QUuid(b),QDateTime::currentSecsSinceEpoch()).isEmpty());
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
    }
};
QTEST_GUILESS_MAIN(OfflineTest)
#include "offline.moc"
