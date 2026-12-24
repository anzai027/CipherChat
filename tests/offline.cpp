#include "accounts.h"
#include "pulse.h"
#include "messenger.h"
#include "secure.h"
#include "spool.h"
#include <QPointer>
#include <QTemporaryDir>
#include <QSqlQuery>
#include <QtTest>
#include <cstdio>
#include <iostream>
#include <memory>
#include <utility>

namespace {
class RecoveryTap final : public MessageRouter {
public:
    explicit RecoveryTap(SecureRouter &router) : router(router) {}
    void route(ClientSession &session,const Message &message) override {
        const auto id=message.fields.value("id").toString();
        if (message.type=="message_status") ++lookups;
        if (message.type=="sealed" && !id.isEmpty() && id==drop) {
            drop.clear();
            return;
        }
        if (message.type=="sealed" && !id.isEmpty() && id==delay) {
            delay.clear();
            delayed=&session;
            sealed=message;
            return;
        }
        if (message.type=="sealed" && !id.isEmpty() && id==cut) {
            before=message.fields.value("cipher").toString();
            cut.clear();
            router.route(session,message);
            session.socket->abort();
            return;
        }
        if (message.type=="sealed" && !id.isEmpty() && id==observe)
            after=message.fields.value("cipher").toString();
        if (pause && message.type=="proof" && message.fields.value("mode")=="recover" &&
            message.fields.contains("bundles")) {
            paused=&session;
            proof=message;
            return;
        }
        if (message.type=="proof") QObject::connect(&session,&ClientSession::authenticated,&session,
            [this,&session]{wires.insert(session.name,&session);},Qt::SingleShotConnection);
        router.route(session,message);
    }
    void remove(ClientSession &session) override {
        if (wires.value(session.name)==&session) wires.remove(session.name);
        if (paused==&session) { paused.clear(); proof={}; }
        if (delayed==&session) { delayed.clear(); sealed={}; }
        router.remove(session);
    }
    void releaseSealed() {
        if (!delayed) return;
        const auto session=std::exchange(delayed,{});
        route(*session,std::exchange(sealed,{}));
    }
    void release() {
        pause=false;
        if (!paused) return;
        const auto session=std::exchange(paused,{});
        route(*session,std::exchange(proof,{}));
    }
    QHash<QString,QPointer<ClientSession>> wires;
    QPointer<ClientSession> paused, delayed;
    QString drop, delay, cut, observe, before, after;
    int lookups=0;
    bool pause=false;
private:
    SecureRouter &router;
    Message proof, sealed;
};

struct Host {
    explicit Host(const QTemporaryDir &folder,bool shared=false)
        : accounts(folder.filePath("accounts.sqlite")), spool(folder.filePath(shared ? "accounts.sqlite" : "spool.sqlite")),
          router(folder.filePath(shared ? "accounts.sqlite" : "directory.sqlite"),&accounts,&spool),
          tap(router), server(&tap) {}
    Accounts accounts;
    Spool spool;
    SecureRouter router;
    RecoveryTap tap;
    ChatServer server;
};

class Connection {
public:
    explicit Connection(const QString &path)
        : db(QSqlDatabase::addDatabase("QSQLITE",QUuid::createUuid().toString())) {
        db.setDatabaseName(path);
    }
    ~Connection() {
        const auto name=db.connectionName();
        db.close();
        db={};
        QSqlDatabase::removeDatabase(name);
    }
    bool exec(const QString &sql) { return QSqlQuery(db).exec(sql); }
    QSqlDatabase db;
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
        connect(&bob,&Messenger::stopped,this,[&b](const QString &reason) {
            if (b.isEmpty()) qWarning().noquote() << "fixture Bob initial login stopped:" << reason;
        });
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
        QCOMPARE(host.spool.status(QUuid(owner),QUuid(peer),QUuid(old)).value,"queued");
        const auto code=QString::fromLatin1(ticket.toBase64());
        stranger.recoverAccount("localhost",port,ca,"bob","wrong-test-password",code);
        QTRY_COMPARE(denied.size(),1);
        QCOMPARE(denied.first().first().toString(),"invalid_recovery");
        replacement.recoverAccount("localhost",port,ca,"bob",password,code);
        QTRY_COMPARE(ready.size(),1);
        QCOMPARE(replacement.address(),peer);
        QVERIFY(host.accounts.profile(QUuid(peer)).value("key")!=original.value("key"));
        QVERIFY(host.spool.fetch(QUuid(peer),QDateTime::currentSecsSinceEpoch()).isEmpty());
        QCOMPARE(host.spool.status(QUuid(owner),QUuid(peer),QUuid(old)).value,"device_replaced");
        QTRY_COMPARE(alice.trust(peer),"changed");
        QVERIFY(!alice.accept(peer));
        const auto blocked=alice.send(peer,"此操作应停发");
        QVERIFY(std::ranges::any_of(result,[&](const auto &row){return row.first()==blocked && !row.at(1).toBool();}));
        QVERIFY(alice.replace(peer));
        QVERIFY(!alice.pendingMessages().contains(old));
        QVERIFY(std::ranges::any_of(result,[&](const auto &row){
            return row.first()==old && !row.at(1).toBool() && row.at(2)=="device_replaced";
        }));
        QTRY_VERIFY(replacement.accept(owner));
        QCOMPARE(alice.trust(peer),"unverified");
        QCOMPARE(alice.number(peer),replacement.number(owner));
        QVERIFY(alice.number(peer)!=number);
        QSignalSpy received(&replacement,&Messenger::received), delivered(&alice,&Messenger::delivered);
        const auto id=alice.send(peer,"更换后的第一条消息");
        QTRY_COMPARE(received.size(),1);
        QCOMPARE(received.first().at(1).toString(),QStringLiteral("更换后的第一条消息"));
        QTRY_COMPARE(delivered.size(),1);
        QCOMPARE(delivered.first().first().toString(),id);
        QTest::qWait(1000);
        bob.loginAccount("localhost",port,ca,{},"bob",password,false);
        QTRY_COMPARE(stopped.size(),2);
        QCOMPARE(stopped.last().first().toString(),"account_device_conflict");
        stranger.recoverAccount("localhost",port,ca,"bob",password,code);
        QTRY_COMPARE(denied.size(),2);
        QCOMPARE(denied.last().first().toString(),"invalid_recovery");
    }

    void recoveryBarriers() {
        Pulse pulse("recovery");
        QVERIFY(pulse.start());
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert=folder.filePath("cert"), ca=cert+"/ca.pem", path=folder.filePath("accounts.sqlite");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        auto host=std::make_unique<Host>(folder,true);
        QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        const auto port=host->server.port();
        Messenger alice(folder.filePath("alice")), bob(folder.filePath("bob"));
        QSignalSpy login(&alice,&Messenger::online), old(&bob,&Messenger::online), closed(&bob,&Messenger::stopped);
        QSignalSpy roster(&alice,&Messenger::roster);
        const QString password="recovery-barrier-test-password";
        alice.loginAccount("localhost",port,ca,"Alice","alice",password,true);
        bob.loginAccount("localhost",port,ca,"Bob","bob",password,true);
        QTRY_COMPARE(login.size(),1);
        QTRY_COMPARE(old.size(),1);
        const auto owner=alice.address(), peer=bob.address();
        const QUuid id(peer);
        QCOMPARE(host->accounts.relate(QUuid(owner),id,"request"),QString());
        bob.accountAction("contact",{{"to",owner},{"action","accept"}});
        QTRY_VERIFY(alice.accept(peer));
        const auto before=host->accounts.profile(id);
        bob.logout();
        QTRY_COMPARE(closed.size(),1);
        const auto ticket=host->accounts.recovery("bob");
        QCOMPARE(ticket.size(),24);
        const auto code=QString::fromLatin1(ticket.toBase64());
        const auto vault=folder.filePath("replacement");

        // REC-02, REC-07
        host->tap.pause=true;
        QProcess child;
        pulse.mark("launch");
        child.start(QCoreApplication::applicationFilePath(),
                    {"--recovery-child",vault,QString::number(port),ca});
        QVERIFY(child.waitForStarted());
        pulse.mark("started");
        const auto input=QJsonDocument(QJsonObject{{"pass",password},{"code",code}}).toJson(QJsonDocument::Compact);
        QCOMPARE(child.write(input),input.size());
        child.closeWriteChannel();
        pulse.mark("submitted");
        QTRY_VERIFY(host->tap.paused);
        pulse.mark("received");
        QCOMPARE(host->accounts.profile(id),before);
        QCOMPARE(alice.trust(peer),"unverified");
        QVERIFY(!host->tap.wires.contains("Bob"));
        auto *aliceWire=host->tap.wires.value("Alice").data();
        QVERIFY(aliceWire);
        QSignalSpy notice(&alice,&Messenger::notice);
        host->router.route(*aliceWire,{"claim",{{"to",peer},{"generation",2},
            {"id",QUuid::createUuid().toString(QUuid::WithoutBraces)}}});
        QTRY_COMPARE(notice.size(),1);
        QCOMPARE(notice.first().first().toString(),"identity_version_mismatch");
        child.kill();
        QVERIFY(child.waitForFinished());
        QVERIFY(child.exitStatus()==QProcess::CrashExit || child.exitCode()!=0);
        QTRY_VERIFY(!host->tap.paused);
        pulse.mark("interrupted");
        QCOMPARE(host->accounts.profile(id),before);

        // REC-03, REC-06
        Connection db(path);
        QVERIFY(db.db.open());
        QVERIFY(db.exec("CREATE TRIGGER reject_bundle BEFORE INSERT ON bundles "
                        "WHEN NEW.slot=(SELECT MIN(slot)+1 FROM bundles WHERE account=NEW.account) "
                        "BEGIN SELECT RAISE(ABORT,'fixture'); END"));
        auto replacement=std::make_unique<Messenger>(vault);
        QSignalSpy failed(replacement.get(),&Messenger::stopped), notReady(replacement.get(),&Messenger::online);
        host->tap.pause=false;
        replacement->recoverAccount("localhost",port,ca,"bob",password,code);
        QTRY_COMPARE(failed.size(),1);
        QCOMPARE(failed.first().first().toString(),"recovery_storage");
        pulse.mark("rollback");
        QCOMPARE(notReady.size(),0);
        QCOMPARE(host->accounts.profile(id),before);
        QCOMPARE(host->accounts.recoveryAccount("bob",password.toUtf8(),ticket),id);
        Directory directory(path);
        QCOMPARE(directory.available(id),2);
        QVERIFY(db.exec("DROP TRIGGER reject_bundle"));
        replacement.reset();

        // REC-08, REC-09
        host.reset();
        QVERIFY(db.exec("ALTER TABLE accounts DROP COLUMN generation"));
        host=std::make_unique<Host>(folder,true);
        QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",port),QString());
        QCOMPARE(host->accounts.profile(id),before);
        host->tap.pause=true;
        replacement=std::make_unique<Messenger>(vault);
        QSignalSpy interrupted(replacement.get(),&Messenger::stopped);
        replacement->recoverAccount("localhost",port,ca,"bob",password,code);
        QTRY_VERIFY(host->tap.paused);
        host->tap.release();
        pulse.mark("release");
        QCOMPARE(host->accounts.profile(id).value("generation").toInteger(),2);
        QCOMPARE(directory.available(id),2);
        host.reset();
        QTRY_COMPARE(interrupted.size(),1);
        replacement.reset();
        host=std::make_unique<Host>(folder,true);
        QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",port),QString());
        QCOMPARE(host->accounts.profile(id).value("generation").toInteger(),2);
        QCOMPARE(directory.available(id),2);
        replacement=std::make_unique<Messenger>(vault);
        QSignalSpy ready(replacement.get(),&Messenger::online), denied(replacement.get(),&Messenger::stopped);
        replacement->recoverAccount("localhost",port,ca,"bob",password,code);
        QTRY_COMPARE(denied.size(),1);
        QCOMPARE(denied.first().first().toString(),"invalid_recovery");
        replacement->loginAccount("localhost",port,ca,{},"bob",password,false);
        QTRY_COMPARE(ready.size(),1);
        QCOMPARE(replacement->address(),peer);
        pulse.mark("restored");
        QTRY_COMPARE(login.size(),2);
        QTRY_COMPARE(alice.trust(peer),"changed");
        QVERIFY(alice.replace(peer));
        QTRY_VERIFY(replacement->accept(owner));
        QVERIFY(QFile::copy(folder.filePath("bob"),folder.filePath("retired")));
        Device retired(folder.filePath("retired"));
        const auto retiredKey=retired.identity().data;
        const auto first=retired.issue(), second=retired.issue();
        QVERIFY(first.ok() && second.ok());
        const auto next=host->accounts.recovery("bob");
        QCOMPARE(next.size(),24);
        const auto version=host->accounts.profile(id);
        QCOMPARE(host->accounts.replace(id,retired.address().device,retiredKey,next,{first.data,second.data}),"invalid_recovery");
        QCOMPARE(host->accounts.profile(id),version);
        QCOMPARE(host->accounts.recoveryAccount("bob",password.toUtf8(),next),id);
        QCOMPARE(host->accounts.enroll(QUuid::createUuid(),retired.address().device,retiredKey,
                                      "retired","Retired",password.toUtf8()),"registration_unavailable");

        // REC-14
        auto *wire=host->tap.wires.value("Alice").data();
        QVERIFY(wire);
        auto current=host->accounts.profile(id);
        current.insert("online",true);
        QTRY_COMPARE(roster.last().first().toJsonArray().first().toObject(),current);
        const auto seen=roster.size();
        QVERIFY(Protocol::write(*wire->socket,{"roster",{{"devices",QJsonArray{current}}}}));
        QVERIFY(Protocol::write(*wire->socket,{"roster",{{"devices",QJsonArray{before}}}}));
        QTRY_COMPARE(roster.size(),seen+2);
        QCOMPARE(roster.last().first().toJsonArray().first().toObject(),current);
        QCOMPARE(alice.trust(peer),"unverified");
        QSignalSpy delivered(&alice,&Messenger::delivered);
        const auto sent=alice.send(peer,"recovery barrier fixture");
        QTRY_COMPARE(delivered.size(),1);
        QCOMPARE(delivered.first().first().toString(),sent);

        // REC-13
        for (int generation=3;generation<=4;++generation) {
            replacement.reset();
            host.reset();
            host=std::make_unique<Host>(folder,true);
            QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",port),QString());
            QTRY_COMPARE(login.size(),generation);
            const auto next=host->accounts.recovery("bob");
            QCOMPARE(next.size(),24);
            replacement=std::make_unique<Messenger>(folder.filePath(QString::number(generation)));
            QSignalSpy joined(replacement.get(),&Messenger::online);
            QSignalSpy received(replacement.get(),&Messenger::received);
            replacement->recoverAccount("localhost",port,ca,"bob",password,QString::fromLatin1(next.toBase64()));
            QTRY_COMPARE(joined.size(),1);
            QCOMPARE(replacement->address(),peer);
            QCOMPARE(host->accounts.profile(id).value("generation").toInteger(),generation);
            QTRY_COMPARE(alice.trust(peer),"changed");
            QVERIFY(alice.replace(peer));
            QTRY_VERIFY(replacement->accept(owner));
            const auto message=alice.send(peer,"consecutive recovery fixture");
            QTRY_COMPARE(received.size(),1);
            QTRY_COMPARE(delivered.size(),generation-1);
            QCOMPARE(delivered.last().first().toString(),message);
            pulse.mark("delivered");
        }
    }

    void recoveryClaims() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path=folder.filePath("accounts.sqlite");
        Device bob(folder.filePath("bob")), alice(folder.filePath("alice")), carol(folder.filePath("carol"));
        Directory directory(path);
        QVERIFY(directory.ready());
        const auto owner=bob.address(), a=alice.address(), c=carol.address();
        const auto key=bob.identity().data;
        QVERIFY(directory.bind(owner.account,owner.device,key));
        QVERIFY(directory.bind(a.account,a.device,alice.identity().data));
        QVERIFY(directory.bind(c.account,c.device,carol.identity().data));
        const auto first=bob.issue(), second=bob.issue();
        QVERIFY(first.ok() && second.ok());
        auto changed=QJsonDocument::fromJson(first.data).object();
        changed.remove("kyber");
        QCOMPARE(directory.upload(owner.account,key,QJsonDocument(changed).toJson()),"invalid_bundle");
        changed=QJsonDocument::fromJson(first.data).object();
        auto signature=changed.value("signature").toArray();
        signature[0]=signature[0].toInt() ^ 1;
        changed.insert("signature",signature);
        QCOMPARE(directory.upload(owner.account,key,QJsonDocument(changed).toJson()),"invalid_bundle");
        QCOMPARE(directory.upload(owner.account,key,first.data),QString());
        QCOMPARE(directory.upload(owner.account,key,second.data),QString());
        const auto id=QUuid::createUuid();
        QCOMPARE(directory.claim(owner.account,a.account,id,alice.identity().data).error,"prekey_device_replaced");
        QCOMPARE(directory.available(owner.account),2);
        Connection db(path);
        QVERIFY(db.db.open());

        // REC-04
        QVERIFY(db.exec("CREATE TRIGGER reject_claim BEFORE UPDATE OF claimant ON bundles "
                        "BEGIN SELECT RAISE(ABORT,'fixture'); END"));
        QCOMPARE(directory.claim(owner.account,a.account,id,key).error,"prekey_storage");
        QCOMPARE(directory.available(owner.account),2);
        QVERIFY(db.exec("DROP TRIGGER reject_claim"));
        QVERIFY(db.exec("BEGIN"));
        QVERIFY(db.exec("SELECT material FROM bundles"));
        QCOMPARE(directory.claim(owner.account,a.account,id,key).error,"prekey_busy");
        QVERIFY(db.exec("ROLLBACK"));
        QCOMPARE(directory.available(owner.account),2);

        // REC-05
        Directory::Claim one, two;
        int done=0;
        QMetaObject::invokeMethod(this,[&]{one=directory.claim(owner.account,a.account,id,key); ++done;},Qt::QueuedConnection);
        QMetaObject::invokeMethod(this,[&]{two=directory.claim(owner.account,c.account,id,key); ++done;},Qt::QueuedConnection);
        QTRY_COMPARE(done,2);
        QCOMPARE(one.error,QString());
        QCOMPARE(two.error,QString());
        QVERIFY(!one.data.isEmpty() && !two.data.isEmpty() && one.data!=two.data);
        QCOMPARE(directory.claim(owner.account,a.account,id,key).data,one.data);
        QCOMPARE(directory.claim(owner.account,c.account,id,key).data,two.data);
        QCOMPARE(directory.claim(owner.account,c.account,QUuid::createUuid(),key).error,"no_prekey");
    }

    void expiry() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert=folder.filePath("cert"), ca=cert+"/ca.pem";
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        auto host=std::make_unique<Host>(folder,true);
        QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",0),QString());
        const auto port=host->server.port();
        Messenger alice(folder.filePath("alice"),true), bob(folder.filePath("bob"),true);
        QSignalSpy loginA(&alice,&Messenger::online), loginB(&bob,&Messenger::online);
        QSignalSpy result(&alice,&Messenger::result), opened(&bob,&Messenger::receivedMessage);
        QSignalSpy delivered(&alice,&Messenger::delivered);
        const QString password="expiry-test-synthetic-password";
        alice.loginAccount("localhost",port,ca,"Alice","alice",password,true);
        bob.loginAccount("localhost",port,ca,"Bob","bob",password,true);
        QTRY_COMPARE(loginA.size(),1);
        QTRY_COMPARE(loginB.size(),1);
        const auto a=alice.address(), b=bob.address();
        alice.accountAction("contact",{{"to",b},{"action","request"}});
        QTRY_COMPARE(host->accounts.relations(QUuid(b)).value("requests").toArray().size(),1);
        bob.accountAction("contact",{{"to",a},{"action","accept"}});
        QTRY_VERIFY(alice.accept(b));
        QTRY_VERIFY(bob.accept(a));
        QSignalSpy closed(&bob,&Messenger::stopped);
        bob.logout();
        QTRY_COMPARE(closed.size(),1);
        const auto first=alice.send(b,"expires while the sender is online");
        QTRY_COMPARE(result.size(),1);
        QCOMPARE(result.last().at(2).toString(),"queued");
        const auto now=QDateTime::currentSecsSinceEpoch();
        {
            Connection sql(folder.filePath("accounts.sqlite"));
            QVERIFY(sql.db.open());
            QVERIFY(sql.exec("UPDATE envelopes SET expiry="+QString::number(now+10)+" WHERE cipher IS NOT NULL"));
        }
        const auto queued=host->spool.fetch(QUuid(b),now+9);
        QCOMPARE(queued.size(),1);
        QTRY_VERIFY(host->tap.lookups>0);
        QVERIFY(host->router.sweep(now+10));
        QTRY_COMPARE(result.size(),2);
        QCOMPARE(result.last().at(0).toString(),first);
        QCOMPARE(result.last().at(2).toString(),"message_expired");
        QVERIFY(!alice.retry(b,first));
        QVERIFY(host->router.sweep(now+10));
        QVERIFY(!alice.pendingMessages().contains(first));
        QVERIFY(host->spool.fetch(QUuid(b),now+10).isEmpty());
        QCOMPARE(host->spool.save(QUuid(a),QUuid(b),QUuid(first),queued.first().cipher,now+10),"message_expired");
        QCOMPARE(host->spool.status(QUuid::createUuid(),QUuid(b),QUuid(first)).value,"unknown");
        const auto wire=host->tap.wires.value("Alice");
        QVERIFY(wire && Protocol::write(*wire->socket,{"message_state",{{"to",b},{"id",first},{"state","message_expired"}}}));
        const auto second=alice.send(b,"expired notification lost before reconnect");
        QTRY_COMPARE(result.size(),3);
        QVERIFY(alice.pendingMessages().contains(second));
        {
            Connection sql(folder.filePath("accounts.sqlite"));
            QVERIFY(sql.db.open());
            QVERIFY(sql.exec("UPDATE envelopes SET expiry=1 WHERE cipher IS NOT NULL"));
        }
        host.reset();
        host=std::make_unique<Host>(folder,true);
        host->tap.drop=second;
        QCOMPARE(host->server.start(cert+"/server.pem",cert+"/server.key",port),QString());
        QTRY_COMPARE(loginA.size(),2);
        QTRY_COMPARE(result.size(),4);
        QVERIFY(host->tap.drop.isEmpty() && host->tap.lookups>0);
        QCOMPARE(result.last().at(0).toString(),second);
        QCOMPARE(result.last().at(2).toString(),"message_expired");
        QVERIFY(!alice.pendingMessages().contains(second));
        QCOMPARE(alice.historyPage(b,0).value("rows").toList().last().toMap().value("progress").toInt(),-1);
        bob.loginAccount("localhost",port,ca,"Bob","bob",password,false);
        QTRY_COMPARE(loginB.size(),2);
        const auto fresh=alice.send(b,"fresh logical message after expiry");
        QVERIFY(fresh!=first && fresh!=second);
        QTRY_COMPARE(opened.size(),1);
        QCOMPARE(opened.first().at(1).toString(),fresh);
        QTRY_COMPARE(delivered.size(),1);
        QCOMPARE(delivered.first().first().toString(),fresh);

        bob.logout();
        QTRY_COMPARE(closed.size(),2);
        const auto retry=QUuid::createUuid().toString(QUuid::WithoutBraces);
        host->tap.cut=retry;
        host->tap.observe=retry;
        alice.send(b,"commit completed before acknowledgement was lost",retry);
        QTRY_VERIFY(!host->tap.before.isEmpty());
        QTRY_COMPARE(loginA.size(),3);
        QTRY_VERIFY(!host->tap.after.isEmpty());
        QCOMPARE(host->tap.after,host->tap.before);
        QCOMPARE(host->spool.fetch(QUuid(b),QDateTime::currentSecsSinceEpoch()).size(),1);
        bob.loginAccount("localhost",port,ca,"Bob","bob",password,false);
        QTRY_COMPARE(loginB.size(),3);
        QTRY_COMPARE(opened.size(),2);
        QCOMPARE(opened.last().at(1).toString(),retry);
        QTRY_COMPARE(delivered.size(),2);
        QCOMPARE(delivered.last().first().toString(),retry);

        const auto late=QUuid::createUuid().toString(QUuid::WithoutBraces);
        host->tap.delay=late;
        alice.send(b,"save acknowledgement arrives after the timer",late);
        QTRY_VERIFY(host->tap.delayed);
        const auto saw=[&](bool ok,const QString &reason) {
            return std::ranges::any_of(result,[&](const auto &row) {
                return row.first()==late && row.at(1).toBool()==ok && row.at(2)==reason;
            });
        };
        QTRY_VERIFY_WITH_TIMEOUT(saw(false,"delivery_unknown"),7000);
        QVERIFY(alice.pendingMessages().contains(late));
        host->tap.releaseSealed();
        QTRY_VERIFY(saw(true,"stored"));
        QTRY_COMPARE(opened.size(),3);
        QTRY_COMPARE(delivered.size(),3);
        QCOMPARE(delivered.last().first().toString(),late);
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
        {
            Connection old(path);
            QVERIFY(old.db.open());
            QVERIFY(old.exec("ALTER TABLE envelopes DROP COLUMN terminal"));
        }
        Spool spool(path);
        QVERIFY(spool.ready());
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
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.value(1)=="--recovery-child") {
        if (args.size()!=5) return 2;
        std::string input;
        std::getline(std::cin,input);
        const auto fields=QJsonDocument::fromJson(QByteArray::fromStdString(input)).object();
        Messenger device(args[2]);
        QObject::connect(&device,&Messenger::stopped,&app,[]{ QCoreApplication::exit(1); });
        device.recoverAccount("localhost",args[3].toUShort(),args[4],"bob",
                              fields.value("pass").toString(),fields.value("code").toString());
        return app.exec();
    }
    OfflineTest tests;
    return QTest::qExec(&tests,argc,argv);
}
#include "offline.moc"
