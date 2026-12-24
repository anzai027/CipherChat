#include "probe.h"
#include "groupbook.h"
#include "groupledger.h"
#include "spool.h"
#include "accounts.h"
#include "messenger.h"
#include "secure.h"
#include "engine.h"
#include "device.h"
#include "blobstore.h"
#include "blobtransfer.h"
#include "attachment.h"

#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QFile>
#include <QElapsedTimer>
#include <QTimer>
#include <QProcess>
#include <QSqlQuery>
#include <QScopeGuard>
#include <QPointer>

namespace {
struct Client {
    CryptoEngine crypto{CryptoEngine::Role::Alice};
    GroupMember identity{QUuid::createUuid(), 1, 1, crypto.identity().data};

    GroupEvent event(const GroupState &state, QString action, GroupMember target = {},
                     QString name = {}) {
        GroupEvent row{state.group(), state.epoch() + 1, state.head(),
                       identity, action, target, name, {}, {}};
        if (state.group().isNull()) row.group = QUuid::createUuid();
        row.signature = crypto.sign(row.digest()).data;
        return row;
    }
    GroupState::Pin pin() const {
        return [this](const GroupMember &key) { return key == identity; };
    }
};
using Result = GroupState::Result;
using Role = GroupState::Role;
}

class GroupProof : public QObject {
    Q_OBJECT
    QElapsedTimer elapsed;
    QTimer pulse;
    qint64 last=0, peak=0;
    int samples=0;

    void mark(const char *stage) const {
        qInfo()<<"group-ms"<<stage<<elapsed.elapsed();
    }
private slots:
    void initTestCase() {
        elapsed.start();
        // 按桌面窗口的周期记录测试事件循环停顿。
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6,12,0) && QT_VERSION < QT_VERSION_CHECK(6,13,0)
        pulse.setTimerType(Qt::PreciseTimer);
#endif
        connect(&pulse,&QTimer::timeout,this,[this]{
            const auto now=elapsed.elapsed();
            const auto gap=now-last;
            if (gap>1500) qInfo()<<"group gap-ms"<<gap<<"at"<<now;
            peak=qMax(peak,gap);
            last=now;
            ++samples;
        });
        pulse.start(500);
        QVERIFY(pulse.isActive());
    }
    void cleanupTestCase() {
        pulse.stop();
        qInfo()<<"group samples"<<samples<<"max-ms"<<qMax(peak,elapsed.elapsed()-last);
    }
    void roles();
    void chain();
    void identity();
    void restart();
    void fanout();
    void ledger();
    void authorization();
    void blobs();
    void blobStorage();
    void transfer();
    void managed();
    void messaging();
    void migration();
    void restartDelivery();
};

void GroupProof::roles() {
    Client alice, bob, clara;
    GroupState state;
    QCOMPARE(state.apply(alice.event(state, "create", {}, "CipherChat 群"), alice.pin()), Result::Applied);
    QCOMPARE(state.role(alice.identity.account), Role::Owner);
    QCOMPARE(state.apply(alice.event(state, "invite", bob.identity), {}), Result::Applied);
    QVERIFY(!state.contains(bob.identity.account));
    QCOMPARE(state.apply(clara.event(state, "accept"), {}), Result::Forbidden);
    QCOMPARE(state.apply(bob.event(state, "accept"), {}), Result::Applied);
    QCOMPARE(state.apply(bob.event(state, "invite", clara.identity), {}), Result::Forbidden);
    QCOMPARE(state.apply(alice.event(state, "promote", bob.identity), {}), Result::Applied);
    QCOMPARE(state.apply(bob.event(state, "invite", clara.identity), {}), Result::Applied);
    QCOMPARE(state.apply(clara.event(state, "decline"), {}), Result::Applied);
    QVERIFY(!state.invites().contains(clara.identity.account));
    QCOMPARE(state.apply(bob.event(state, "remove", alice.identity), {}), Result::Forbidden);
    QCOMPARE(state.apply(alice.event(state, "leave"), {}), Result::Forbidden);
    QCOMPARE(state.apply(alice.event(state, "transfer", bob.identity), {}), Result::Applied);
    QCOMPARE(state.role(alice.identity.account), Role::Member);
    QCOMPARE(state.role(bob.identity.account), Role::Owner);
    QCOMPARE(state.apply(alice.event(state, "leave"), {}), Result::Applied);
    QCOMPARE(state.apply(alice.event(state, "edit", {}, "Rejected"), {}), Result::Forbidden);
    QCOMPARE(state.apply(bob.event(state, "dissolve"), {}), Result::Applied);
    QVERIFY(state.closed());
    QCOMPARE(state.apply(bob.event(state, "edit", {}, "Rejected"), {}), Result::Forbidden);
}

void GroupProof::chain() {
    Client alice, bob, clara;
    GroupState state, replica;
    const auto origin = alice.event(state, "create", {}, "Signed");
    QVERIFY(GroupEvent::decode(origin.encode()).has_value());
    auto malformed = origin.encode();
    malformed[2] = "1";
    QVERIFY(!GroupEvent::decode(malformed).has_value());
    QCOMPARE(state.apply(origin, bob.pin()), Result::Untrusted);
    QCOMPARE(state.apply(origin, alice.pin()), Result::Applied);
    const auto invite = alice.event(state, "invite", bob.identity);
    QCOMPARE(replica.apply(invite, alice.pin()), Result::Gap);
    QCOMPARE(replica.apply(origin, alice.pin()), Result::Applied);
    auto forged = invite;
    forged.target = clara.identity;
    QCOMPARE(state.apply(forged, alice.pin()), Result::Invalid);
    auto fork = alice.event(state, "invite", clara.identity);
    QCOMPARE(state.apply(invite, alice.pin()), Result::Applied);
    QCOMPARE(replica.apply(invite, alice.pin()), Result::Applied);
    QCOMPARE(state.apply(origin, alice.pin()), Result::Duplicate);
    QCOMPARE(state.apply(fork, alice.pin()), Result::Conflict);
    forged = bob.event(state, "accept");
    forged.group = QUuid::createUuid();
    QCOMPARE(state.apply(forged, alice.pin()), Result::Invalid);
    auto wrong = bob.event(state, "accept");
    wrong.previous = QByteArray(32, 'x');
    wrong.signature = bob.crypto.sign(wrong.digest()).data;
    QCOMPARE(state.apply(wrong, alice.pin()), Result::Conflict);
    QCOMPARE(state.head(), replica.head());
    QCOMPARE(state.epoch(), 2);
}

void GroupProof::identity() {
    Client alice, bob, replacement;
    GroupState state;
    QCOMPARE(state.apply(alice.event(state, "create", {}, "Identities"), alice.pin()), Result::Applied);
    QCOMPARE(state.apply(alice.event(state, "invite", bob.identity), {}), Result::Applied);
    replacement.identity.account = bob.identity.account;
    replacement.identity.generation = 2;
    QCOMPARE(state.apply(replacement.event(state, "accept"), {}), Result::Forbidden);
    QCOMPARE(state.apply(bob.event(state, "accept"), {}), Result::Applied);
    const auto change = alice.event(state, "replace", replacement.identity);
    QCOMPARE(state.apply(change, bob.pin()), Result::Untrusted);
    QCOMPARE(state.apply(change, replacement.pin()), Result::Applied);
    QCOMPARE(state.members().value(bob.identity.account), replacement.identity);
    QCOMPARE(state.apply(bob.event(state, "leave"), {}), Result::Forbidden);
    QCOMPARE(state.apply(replacement.event(state, "leave"), {}), Result::Applied);
}

void GroupProof::restart() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto path = folder.filePath("groups");
    Client alice, bob, clara;
    GroupState state;
    using Outcome = GroupBook::Outcome;
    const auto origin = alice.event(state, "create", {}, "中文＋🔒");
    const auto group = origin.group;
    QCOMPARE(state.apply(origin, alice.pin()), Result::Applied);
    const auto invite = alice.event(state, "invite", bob.identity);
    QCOMPARE(state.apply(invite, alice.pin()), Result::Applied);
    const auto accept = bob.event(state, "accept");
    QCOMPARE(state.apply(accept, alice.pin()), Result::Applied);
    {
        GroupBook book(path, bob.identity);
        QVERIFY(book.ready());
        QCOMPARE(book.receive(group, {QJsonValue(origin.encode())}, alice.pin()), Outcome::Rejected);
        QCOMPARE(book.receive(group, {origin.encode(), invite.encode()}, clara.pin()), Outcome::Rejected);
        QCOMPARE(book.receive(group, {origin.encode(), invite.encode(), accept.encode()}, alice.pin()), Outcome::Saved);
        QCOMPARE(book.state(group)->head(), state.head());
        GroupBook locked(path, bob.identity);
        QVERIFY(!locked.ready());
    }
    {
        GroupBook wrong(path, clara.identity);
        QVERIFY(!wrong.ready());
    }
    GroupBook book(path, bob.identity);
    QVERIFY(book.ready());
    QVERIFY(book.state(group)->contains(bob.identity.account));
    QCOMPARE(book.receive(group, {QJsonValue(origin.encode())}, {}), Outcome::Duplicate);
    const auto edit = alice.event(state, "edit", {}, "Committed");
    QCOMPARE(state.apply(edit, alice.pin()), Result::Applied);
    const auto remove = alice.event(state, "remove", bob.identity);
    auto forged = remove;
    forged.target = clara.identity;
    QCOMPARE(book.receive(group, {edit.encode(), forged.encode()}, {}), Outcome::Rejected);
    QCOMPARE(book.state(group)->epoch(), 3);
    QVERIFY(QFile::rename(path, path + ".previous"));
    QVERIFY(QDir().mkdir(path));
    QCOMPARE(book.receive(group, {edit.encode(), remove.encode()}, {}), Outcome::Storage);
    QVERIFY(!book.ready());
    QVERIFY(QDir().rmdir(path));
    QVERIFY(QFile::rename(path + ".previous", path));
}

void GroupProof::fanout() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto path = folder.filePath("alice");
    const auto target = folder.filePath("bob");
    Device clara(folder.filePath("clara")), outsider(folder.filePath("outsider"));
    CryptoEngine::Endpoint alice, bob;
    QByteArray packet, second;
    const Device::Group group{QUuid::createUuid(),QUuid::createUuid(),5,QByteArray(32,'a')};
    Device::Group wrong = group;
    wrong.room = QUuid::createUuid();
    const auto serial = QUuid::createUuid(), other = QUuid::createUuid(), quote = QUuid::createUuid();
    const QByteArray body = QStringLiteral("中文 + Hello 🪁").toUtf8() + QByteArray(8000, 'x');
    {
        Device sender(path), recipient(target);
        alice = sender.address();
        bob = recipient.address();
        for (auto *peer : {&recipient,&clara}) {
            QVERIFY(sender.trust(peer->address(),peer->identity().data).ok());
            QVERIFY(peer->trust(alice,sender.identity().data).ok());
            QVERIFY(sender.establish(peer->address(),peer->issue().data).ok());
        }
        QVERIFY(outsider.trust(alice,sender.identity().data).ok());
        packet = sender.sealGroup(bob,serial,group,body,quote.toString(QUuid::WithoutBraces)).data;
        second = sender.sealGroup(clara.address(),other,group,body).data;
        QVERIFY(!packet.isEmpty() && !second.isEmpty() && packet != second);
        QVERIFY(!packet.contains(body) && !second.contains(body));
    }
    Device sender(path);
    QCOMPARE(sender.retryGroup(bob,serial,group),packet);
    QVERIFY(sender.retryGroup(bob,serial,wrong).isEmpty());
    QVERIFY(sender.retry(bob,serial).isEmpty());
    Device::Receipt receipt;
    QVERIFY(!outsider.openGroup(alice,serial,group,packet,receipt).ok());
    {
        Device recipient(target);
        auto tampered = packet;
        tampered[tampered.size()-1] = char(tampered.back() ^ 1);
        QVERIFY(!recipient.openGroup(alice,serial,group,tampered,receipt).ok());
        QVERIFY(!recipient.open(alice,serial,packet,&receipt).ok());
        QVERIFY(!recipient.openGroup(alice,serial,wrong,packet,receipt).ok());
        QVERIFY(receipt.cipher.isEmpty());
        QCOMPARE(recipient.openGroup(alice,serial,group,packet,receipt).data,body);
        QCOMPARE(receipt.reply,quote.toString(QUuid::WithoutBraces));
        QVERIFY(recipient.archived().isEmpty());
    }
    Device recipient(target);
    QCOMPARE(recipient.groupArchive().size(),1);
    Device::Receipt duplicate;
    QCOMPARE(recipient.openGroup(alice,serial,group,packet,duplicate).error,CryptoEngine::Error::Duplicate);
    QCOMPARE(duplicate.cipher,receipt.cipher);
    Device::Receipt result;
    QVERIFY(!sender.openGroup(bob,receipt.id,wrong,receipt.cipher,result,true).ok());
    QVERIFY(sender.openGroup(bob,receipt.id,group,receipt.cipher,result,true).ok());
    QCOMPARE(result.original,serial);
    QVERIFY(result.delivered && sender.retryGroup(bob,serial,group).isEmpty());
    QCOMPARE(sender.retryGroup(clara.address(),other,group),second);
    QCOMPARE(clara.openGroup(alice,other,group,second,result).data,body);
}

void GroupProof::ledger() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto path = folder.filePath("groups.sqlite");
    Client alice, bob, outside;
    GroupState state;
    const auto origin = alice.event(state,"create",{},"Database");
    const auto room = origin.group;
    QCOMPARE(state.apply(origin,alice.pin()),Result::Applied);
    const auto invite = alice.event(state,"invite",bob.identity);
    const Device::Group before{room,QUuid::createUuid(),state.epoch(),state.head()};
    {
        GroupLedger ledger(path);
        QVERIFY(ledger.ready());
        QVERIFY(ledger.append(origin,alice.pin()).isEmpty());
        QCOMPARE(ledger.page(outside.identity,room,0).error,"group_forbidden");
        QVERIFY(ledger.list(bob.identity).rows.isEmpty());

        const auto connection = QUuid::createUuid().toString();
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE",connection);
            db.setDatabaseName(path);
            QVERIFY(db.open());
            QSqlQuery sql(db);
            QVERIFY(sql.exec("CREATE TRIGGER fail_audience BEFORE INSERT ON group_audience"
                             " BEGIN SELECT RAISE(ABORT,'test write fault'); END"));
            QCOMPARE(ledger.append(invite,alice.pin()),"group_storage");
            QCOMPARE(ledger.page(alice.identity,room,0).upto,1);
            QVERIFY(ledger.list(bob.identity).rows.isEmpty());
            QVERIFY(sql.exec("DROP TRIGGER fail_audience"));
        }
        QSqlDatabase::removeDatabase(connection);
        QVERIFY(ledger.append(invite,alice.pin()).isEmpty());
        QVERIFY(ledger.append(invite,alice.pin()).isEmpty());
        QCOMPARE(ledger.page(bob.identity,room,0).rows.size(),2);
    }
    GroupLedger ledger(path);
    QCOMPARE(state.apply(invite,alice.pin()),Result::Applied);
    const auto accept = bob.event(state,"accept");
    QCOMPARE(state.apply(accept,alice.pin()),Result::Applied);
    QVERIFY(ledger.append(accept,{}).isEmpty());
    const Device::Group authorized{room,QUuid::createUuid(),state.epoch(),state.head()};
    QCOMPARE(ledger.authorize(authorized,alice.identity,bob.identity,false,false),QString{});
    QCOMPARE(ledger.authorize(before,alice.identity,bob.identity,true,false),"group_forbidden");
    QCOMPARE(ledger.authorize(authorized,outside.identity,bob.identity,false,false),"group_forbidden");
    const auto remove = alice.event(state,"remove",bob.identity);
    QCOMPARE(state.apply(remove,alice.pin()),Result::Applied);
    QVERIFY(ledger.append(remove,{}).isEmpty());
    QCOMPARE(ledger.authorize(authorized,alice.identity,bob.identity,true,false),"group_forbidden");
    QVERIFY(ledger.append(alice.event(state,"edit",{},"Private update"),{}).isEmpty());
    QCOMPARE(ledger.page(bob.identity,room,0).upto,4);
    QCOMPARE(ledger.page(bob.identity,room,4).rows.size(),0);
    QCOMPARE(ledger.page(alice.identity,room,0).upto,5);
    QVERIFY(ledger.list(bob.identity).rows.isEmpty());
    QCOMPARE(ledger.page(outside.identity,room,0).error,"group_forbidden");
}

namespace {
class GroupWire final : public MessageRouter {
public:
    GroupWire(const QString &path,Accounts &accounts,Spool &spool,GroupLedger &ledger)
        : router(path,&accounts,&spool,&ledger) {}
    void route(ClientSession &session,const Message &message) override {
        const auto &fields=message.fields;
        if (delay && message.type=="group_claim") {
            waiting.append({&session,message});
            return;
        }
        if (session.name==hold && message.type=="group_send" && fields.value("receipt")==false) {
            waiting.append({&session,message});
            return;
        }
        if (session.name==rollback && message.type=="group_page" && fields.value("after").toInteger()>0) {
            Protocol::write(*session.socket,{"group_page",{{"id",fields.value("id")},{"room",fields.value("room")},
                           {"events",QJsonArray{}},{"upto",fields.value("after").toInteger()-1}}});
            return;
        }
        if (session.name==forged && message.type=="group_page" && !fiction.isEmpty()) {
            Protocol::write(*session.socket,{"group_page",{{"id",fields.value("id")},{"room",fields.value("room")},
                           {"events",QJsonArray{QJsonValue(fiction)}},{"upto",fields.value("after").toInteger()+1}}});
            return;
        }
        router.route(session,message);
    }
    void remove(ClientSession &session) override { router.remove(session); }
    void release() {
        hold.clear();
        for (const auto &row : std::exchange(waiting,{})) if (row.first) router.route(*row.first,row.second);
    }
    SecureRouter router;
    bool delay=false;
    QString hold,rollback,forged;
    QJsonArray fiction;
    QList<QPair<QPointer<ClientSession>,Message>> waiting;
};

struct Wire {
    QSslSocket socket;
    Protocol protocol;
    Client client;
    QList<Message> inbox;

    Wire(const QString &root, quint16 port) {
        auto config = QSslConfiguration::defaultConfiguration();
        config.setProtocol(QSsl::TlsV1_3);
        config.setPeerVerifyMode(QSslSocket::VerifyPeer);
        config.setCaCertificates(QSslCertificate::fromPath(root));
        socket.setSslConfiguration(config);
        QObject::connect(&socket,&QSslSocket::readyRead,&socket,[this] {
            Message message;
            while (protocol.next(socket,message)==Protocol::Ready) inbox.append(message);
        });
        socket.connectToHostEncrypted("127.0.0.1",port);
    }
    QString account() const { return client.identity.account.toString(QUuid::WithoutBraces); }
    bool hello(const QString &name) {
        return Protocol::write(socket,{"hello",{{"account",account()},{"name",name},
            {"device",client.identity.device},{"key",QString::fromLatin1(client.identity.key.toBase64())}}});
    }
    Message find(const QString &type,const QString &id={}) const {
        for (const auto &message : inbox) {
            if (message.type==type && (id.isEmpty() || message.fields.value("id")==id)) return message;
        }
        return {};
    }
    bool prove(const QString &name) {
        const QJsonObject profile{{"account",account()},{"name",name},{"device",client.identity.device},
                                  {"key",QString::fromLatin1(client.identity.key.toBase64())}};
        const auto nonce = QByteArray::fromBase64(find("challenge").fields.value("nonce").toString().toLatin1());
        const auto proof = client.crypto.sign(SecureRouter::digest(profile,nonce,socket.peerCertificate()));
        return proof.ok() && Protocol::write(socket,{"proof",{{"mode","register"},{"username",name},
            {"password","local-group-test-only-123"},{"signature",QString::fromLatin1(proof.data.toBase64())}}});
    }
    QString request(const QString &type,QJsonObject fields={}) {
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        fields.insert("id",id);
        return Protocol::write(socket,{type,fields}) ? id : QString{};
    }
};
}

void GroupProof::authorization() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto cert = folder.filePath("cert");
    QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
                               {qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
    const auto path = folder.filePath("accounts.sqlite");
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger ledger(path);
    SecureRouter router(path,&accounts,&spool,&ledger);
    ChatServer server(&router);
    QVERIFY(accounts.ready() && ledger.ready() && router.ready());
    QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString{});

    Wire alice(cert+"/ca.pem",server.port()), bob(cert+"/ca.pem",server.port()), outside(cert+"/ca.pem",server.port());
    for (const auto *wire : {&alice,&bob,&outside}) {
        QTRY_VERIFY(wire->socket.isEncrypted() || wire->socket.state()==QAbstractSocket::UnconnectedState);
        QVERIFY2(wire->socket.isEncrypted(),qPrintable(wire->socket.errorString()));
    }
    const auto denied = outside.request("group_list");
    QTRY_COMPARE(outside.find("error",denied).fields.value("code"),"authentication_required");
    const QStringList names{"alice","bob","outside"};
    const QList wires{&alice,&bob,&outside};
    for (int i=0;i<wires.size();++i) {
        auto *wire = wires.at(i);
        const auto name = names.at(i);
        QVERIFY(wire->hello(name));
        QTRY_COMPARE(wire->find("challenge").type,"challenge");
        QVERIFY(wire->prove(name));
        QTRY_COMPARE(wire->find("welcome").fields.value("groups"),true);
    }
    const auto a = alice.client.identity.account, b = bob.client.identity.account;
    QCOMPARE(accounts.relate(a,b,"request"),QString{});
    QCOMPARE(accounts.relate(b,a,"accept"),QString{});

    GroupState state;
    const auto origin = alice.client.event(state,"create",{},"TLS group");
    auto id = alice.request("group_event",{{"event",origin.encode()}});
    QTRY_COMPARE(alice.find("group_saved",id).fields.value("epoch"),1);
    const QDeadlineTimer throttle(250);
    QCOMPARE(state.apply(origin,alice.client.pin()),Result::Applied);
    const auto room = origin.group.toString(QUuid::WithoutBraces);
    id = outside.request("group_page",{{"room",room},{"after",0}});
    QTRY_COMPARE(outside.find("error",id).fields.value("code"),"group_forbidden");
    id = bob.request("group_event",{{"event",alice.client.event(state,"invite",bob.client.identity).encode()}});
    QTRY_COMPARE(bob.find("error",id).fields.value("code"),"group_forbidden");
    const auto invite = alice.client.event(state,"invite",bob.client.identity);
    QTRY_VERIFY(throttle.hasExpired());
    id = alice.request("group_event",{{"event",invite.encode()}});
    QTRY_COMPARE(alice.find("group_saved",id).fields.value("epoch"),2);
    QCOMPARE(state.apply(invite,alice.client.pin()),Result::Applied);
    id = bob.request("group_page",{{"room",room},{"after",0}});
    QTRY_COMPARE(bob.find("group_page",id).fields.value("events").toArray().size(),2);
    const auto accept=bob.client.event(state,"accept");
    id=bob.request("group_event",{{"event",accept.encode()}});
    QTRY_COMPARE(bob.find("group_saved",id).fields.value("epoch"),3);
    QCOMPARE(state.apply(accept,alice.client.pin()),Result::Applied);
    const Device::Group group{origin.group,QUuid::createUuid(),state.epoch(),state.head()};
    id=outside.request("group_send",{{"group",group.encode()},{"to",alice.account()},
                    {"generation",1},{"receipt",false},{"cipher","AgE="}});
    QTRY_COMPARE(outside.find("error",id).fields.value("code"),"group_forbidden");
    QVERIFY(spool.fetch(a,QDateTime::currentSecsSinceEpoch()).isEmpty());
}

void GroupProof::blobs() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto cert=folder.filePath("cert"), path=folder.filePath("accounts.sqlite");
    QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
                               {qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger groups(path);
    BlobStore store(folder.path());
    SecureRouter router(path,&accounts,&spool,&groups,&store);
    ChatServer server(&router);
    QVERIFY(store.ready());
    QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString{});
    Wire alice(cert+"/ca.pem",server.port()), bob(cert+"/ca.pem",server.port()), outsider(cert+"/ca.pem",server.port());
    const QList wires{&alice,&bob,&outsider};
    const QStringList names{"alice","bob","outsider"};
    for (int i=0;i<wires.size();++i) {
        auto *wire=wires.at(i);
        QTRY_VERIFY(wire->socket.isEncrypted());
        QVERIFY(wire->hello(names.at(i)));
        QTRY_COMPARE(wire->find("challenge").type,"challenge");
        QVERIFY(wire->prove(names.at(i)));
        QTRY_COMPARE(wire->find("welcome").type,"welcome");
    }
    QCOMPARE(accounts.relate(QUuid(alice.account()),QUuid(bob.account()),"request"),QString{});
    QCOMPARE(accounts.relate(QUuid(bob.account()),QUuid(alice.account()),"accept"),QString{});

    const auto issued=alice.client.crypto.issue();
    QVERIFY(issued.ok());
    const auto uploadId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const Message uploadFrame{"upload",{{"id",uploadId},{"bundle",QString::fromLatin1(issued.data.toBase64())}}};
    QVERIFY(Protocol::write(alice.socket,uploadFrame));
    QTRY_COMPARE(alice.find("published",uploadId).fields.value("stock").toInt(),1);
    alice.inbox.clear();
    QVERIFY(Protocol::write(alice.socket,uploadFrame));
    QTRY_COMPARE(alice.find("published",uploadId).fields.value("stock").toInt(),1);
    const QJsonObject destination{{"to",alice.account()},{"generation",1}};
    const auto request=bob.request("claim",destination);
    QTRY_COMPARE(bob.find("bundle",request).type,"bundle");
    QVERIFY(QByteArray::fromBase64(bob.find("bundle",request).fields.value("material").toString().toLatin1())==issued.data);
    alice.inbox.clear();
    QVERIFY(Protocol::write(alice.socket,uploadFrame));
    QTRY_COMPARE(alice.find("published",uploadId).fields.value("stock").toInt(-1),0);
    const auto exhausted=bob.request("claim",destination);
    QTRY_COMPARE(bob.find("error",exhausted).fields.value("code"),"no_prekey");
    const QByteArray body=QByteArray(30000,'-')+"synthetic file body";
    QFile source(folder.filePath("source")), cipher(folder.filePath("cipher"));
    QVERIFY(source.open(QIODevice::WriteOnly));
    QCOMPARE(source.write(body),body.size());
    source.close();
    QVERIFY(source.open(QIODevice::ReadOnly));
    Attachment::Description description{QUuid::createUuid(),QUuid::createUuid(),body.size(),"test.txt","text/plain"};
    Attachment::Key key;
    QCOMPARE(Attachment::Codec::seal(source,cipher.fileName(),description,key),Attachment::Error::Ok);
    QVERIFY(cipher.open(QIODevice::ReadOnly));
    const auto id=description.blob.toString(QUuid::WithoutBraces);
    const auto send=[&](Wire &wire,const QString &type,QJsonObject fields=QJsonObject{}) {
        wire.inbox.clear();
        fields.insert("id",id);
        return Protocol::write(wire.socket,{type,fields});
    };
    QVERIFY(send(outsider,"blob_begin",{{"group",QJsonArray{}},{"peers",QJsonArray{bob.account()}},
                                        {"bytes",cipher.size()}}));
    QTRY_COMPARE(outsider.find("error",id).fields.value("code"),"blob_unavailable");
    QVERIFY(send(alice,"blob_begin",{{"group",QJsonArray{}},{"peers",QJsonArray{bob.account()}},
                                      {"bytes",cipher.size()}}));
    QTRY_COMPARE(alice.find("blob_ack",id).type,"blob_ack");
    QVERIFY(send(bob,"blob_stat"));
    QTRY_COMPARE(bob.find("error",id).fields.value("code"),"blob_unavailable");
    QVERIFY(send(alice,"blob_chunk",{{"offset",1},{"data","YQ=="}}));
    QTRY_COMPARE(alice.find("error",id).fields.value("code"),"blob_range");
    QVERIFY(send(alice,"blob_finish"));
    QTRY_COMPARE(alice.find("error",id).fields.value("code"),"blob_incomplete");
    for (qint64 pos=0;pos<cipher.size();) {
        const auto bytes=cipher.read(BlobStore::part);
        QVERIFY(!bytes.isEmpty());
        QVERIFY(send(alice,"blob_chunk",{{"offset",pos},{"data",QString::fromLatin1(bytes.toBase64())}}));
        QTRY_COMPARE(alice.find("blob_ack",id).type,"blob_ack");
        pos+=bytes.size();
    }
    QVERIFY(send(alice,"blob_finish"));
    QTRY_COMPARE(alice.find("blob_ack",id).type,"blob_ack");
    QVERIFY(send(outsider,"blob_read",{{"offset",0}}));
    QTRY_COMPARE(outsider.find("error",id).fields.value("code"),"blob_unavailable");
    QVERIFY(send(bob,"blob_stat"));
    QTRY_COMPARE(bob.find("blob_info",id).fields.value("bytes").toInteger(),cipher.size());
    QFile download(folder.filePath("download"));
    QVERIFY(download.open(QIODevice::WriteOnly));
    for (qint64 pos=0;pos<cipher.size();) {
        QVERIFY(send(bob,"blob_read",{{"offset",pos}}));
        QTRY_COMPARE(bob.find("blob_data",id).fields.value("offset").toInteger(-1),pos);
        const auto data=QByteArray::fromBase64(bob.find("blob_data",id).fields.value("data").toString().toLatin1());
        QVERIFY(!data.isEmpty());
        QVERIFY(!data.contains(body));
        QCOMPARE(download.write(data),data.size());
        pos+=data.size();
    }
    download.close();
    QVERIFY(download.open(QIODevice::ReadOnly));
    const auto output=folder.filePath("verified");
    QCOMPARE(Attachment::Codec::open(download,output,description,key),Attachment::Error::Ok);
    QFile verified(output);
    QVERIFY(verified.open(QIODevice::ReadOnly));
    QCOMPARE(verified.readAll(),body);
    QCOMPARE(accounts.relate(QUuid(bob.account()),QUuid(alice.account()),"block"),QString{});
    QVERIFY(send(bob,"blob_stat"));
    QTRY_COMPARE(bob.find("error",id).fields.value("code"),"blob_unavailable");
    const auto future=QDateTime::currentSecsSinceEpoch()+BlobStore::lifetime+1;
    QVERIFY(store.sweep(future));
    QVERIFY(store.lookup(description.blob,future).owner.isNull());
}

void GroupProof::transfer() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto cert=folder.filePath("cert"), path=folder.filePath("accounts.sqlite");
    QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
                               {qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger groups(path);
    BlobStore store(folder.path());
    SecureRouter router(path,&accounts,&spool,&groups,&store);
    struct Cut final : MessageRouter {
        explicit Cut(SecureRouter &router): router(router) {}
        SecureRouter &router;
        QString stop,first,id;
        bool matched=false;
        void route(ClientSession &session,const Message &message) override {
            if (message.type=="blob_chunk" && message.fields.value("offset")==0) {
                if (stop=="blob_chunk") {
                    first=message.fields.value("data").toString();
                    id=message.fields.value("id").toString();
                } else if (!first.isEmpty() && message.fields.value("id")==id)
                    matched=message.fields.value("data")==first;
            }
            if (stop==message.type && message.fields.value("offset").toInteger()>0) {
                stop.clear();
                QMetaObject::invokeMethod(session.socket,&QSslSocket::abort,Qt::QueuedConnection);
                return;
            }
            router.route(session,message);
        }
        void remove(ClientSession &session) override { router.remove(session); }
    } cut(router);
    ChatServer server(&cut);

    QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString{});
    Messenger alice(folder.filePath("alice"),true);
    auto holder=std::make_unique<Messenger>(folder.filePath("bob"),true);
    auto &bob=*holder;
    QSignalSpy a(&alice,&Messenger::online), b(&bob,&Messenger::online);
    alice.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Alice","alice","synthetic-blob-test-123",true);
    bob.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Bob","bob","synthetic-blob-test-123",true);
    QTRY_COMPARE(a.size(),1);
    QTRY_COMPARE(b.size(),1);
    alice.accountAction("contact",{{"to",bob.address()},{"action","request"}});
    QTRY_COMPARE(accounts.relations(QUuid(bob.address())).value("requests").toArray().size(),1);
    bob.accountAction("contact",{{"to",alice.address()},{"action","accept"}});
    QTRY_VERIFY(alice.accept(bob.address()));
    QTRY_VERIFY(bob.accept(alice.address()));
    const auto number=alice.number(bob.address());
    QCOMPARE(number,bob.number(alice.address()));
    QVERIFY(alice.verify(bob.address(),number));
    QVERIFY(bob.verify(alice.address(),number));

    QByteArray content(70000,'@');
    const auto marker=QUuid::createUuid().toByteArray();
    content.replace(0,marker.size(),marker);
    const auto source=folder.filePath("source"),cipher=folder.filePath("cipher"),staging=folder.filePath("download");
    QFile plain(source);
    QVERIFY(plain.open(QIODevice::WriteOnly));
    QCOMPARE(plain.write(content),content.size());
    plain.close();
    QVERIFY(plain.open(QIODevice::ReadOnly));
    Attachment::Description description{QUuid::createUuid(),QUuid::createUuid(),content.size(),"test.dat","application/octet-stream"};
    Attachment::Key key;
    QCOMPARE(Attachment::Codec::seal(plain,cipher,description,key),Attachment::Error::Ok);
    BlobTransfer upload(alice),download(bob);
    QSignalSpy sent(&upload,&BlobTransfer::completed),received(&download,&BlobTransfer::completed),
        signal(&bob,&Messenger::receivedMessage);
    QElapsedTimer clock;
    clock.start();
    QVERIFY(upload.upload(description.blob,cipher,QJsonArray{bob.address()}));
    QTRY_COMPARE(sent.size(),1);
    const auto up=clock.elapsed();
    QVERIFY2(sent.at(0).at(1).toString().isEmpty(),qPrintable(sent.at(0).at(1).toString()));
    BlobTransfer repeated(alice);
    QSignalSpy acknowledged(&repeated,&BlobTransfer::completed), chunks(&repeated,&BlobTransfer::progress);
    QVERIFY(repeated.upload(description.blob,cipher,QJsonArray{bob.address()},{},true));
    QTRY_COMPARE(acknowledged.size(),1);
    QVERIFY(acknowledged.first().at(1).toString().isEmpty());
    QVERIFY(chunks.isEmpty());
    QVERIFY(!alice.send(bob.address(),Attachment::envelope(description,key)).isEmpty());
    QTRY_COMPARE(signal.size(),1);
    QCOMPARE(signal.at(0).at(0).toString(),alice.address());
    Attachment::Description incoming;
    Attachment::Key secret;
    QVERIFY(Attachment::inspect(signal.at(0).at(2).toString(),incoming,&secret));
    const auto raw=key.view().toByteArray();
    QCOMPARE(raw.size(),32);
    QDirIterator files(folder.path(),QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
    int checked=0;
    while (files.hasNext()) {
        QFile disk(files.next());
        if (disk.fileName()==source || disk.fileName().startsWith(cert+"/") || disk.fileName().endsWith(".lock")) continue;
        QVERIFY(disk.open(QIODevice::ReadOnly));
        const auto bytes=disk.readAll();
        QVERIFY(!bytes.contains(marker));
        QVERIFY(!bytes.contains(raw));
        QVERIFY(!bytes.contains(raw.toBase64()));
        QVERIFY(!bytes.contains(Attachment::envelope(description,key).toUtf8()));
        ++checked;
    }
    QVERIFY(checked>=5);
    qInfo()<<"attachment_marker_files"<<checked;
    clock.restart();
    QVERIFY(download.download(incoming.blob,Attachment::Codec::sealedSize(incoming.size),staging));
    QTRY_COMPARE(received.size(),1);
    const auto down=clock.elapsed();
    QVERIFY2(received.at(0).at(1).toString().isEmpty(),qPrintable(received.at(0).at(1).toString()));
    QFile bytes(staging),output(folder.filePath("output"));
    QVERIFY(bytes.open(QIODevice::ReadOnly));
    QCOMPARE(Attachment::Codec::open(bytes,output.fileName(),incoming,secret),Attachment::Error::Ok);
    QVERIFY(output.open(QIODevice::ReadOnly));
    QCOMPARE(output.readAll(),content);
    qInfo()<<"attachment-transfer ciphertext-bytes"<<bytes.size()<<"upload-ms"<<up<<"download-ms"<<down;

    QSignalSpy outgoing(&alice,&Messenger::fileComplete), incomingFile(&bob,&Messenger::fileComplete);
    QVERIFY(alice.sendFile(bob.address(),false,source));
    alice.cancelFile();
    QTRY_COMPARE(outgoing.size(),1);
    QCOMPARE(outgoing.takeFirst().at(1).toString(),"blob_cancelled");
    cut.stop="blob_chunk";
    QVERIFY(alice.sendFile(bob.address(),false,source));
    QTRY_COMPARE(outgoing.size(),1);
    QCOMPARE(outgoing.takeFirst().at(0).toString(),"retry");
    QTRY_COMPARE_WITH_TIMEOUT(a.size(),2,15000);
    QTRY_COMPARE(alice.trust(bob.address()),"verified");
    QVERIFY(alice.retryFile());
    QTRY_COMPARE(outgoing.size(),1);
    QCOMPARE(outgoing.at(0).at(0).toString(),"envelope_attempted");
    QTRY_COMPARE(signal.size(),2);
    QVERIFY(cut.matched);
    const auto fileMessage=signal.at(1).at(1).toString(), exported=folder.filePath("private-export");
    cut.stop="blob_read";
    QVERIFY(bob.saveFile(alice.address(),false,fileMessage,exported));
    QTRY_COMPARE(incomingFile.size(),1);
    QCOMPARE(incomingFile.takeFirst().at(0).toString(),"retry");
    QVERIFY(!QFile::exists(exported));
    QTRY_COMPARE_WITH_TIMEOUT(b.size(),2,15000);
    QVERIFY(bob.retryFile());
    QTRY_COMPARE(incomingFile.size(),1);
    QVERIFY2(incomingFile.at(0).at(1).toString().isEmpty(),qPrintable(incomingFile.at(0).at(1).toString()));
    QCOMPARE(incomingFile.at(0).at(0).toString(),"authenticated");
    QFile actual(exported);
    QVERIFY(actual.open(QIODevice::ReadOnly));
    QCOMPARE(actual.readAll(),content);
    QVERIFY(!bob.saveFile(alice.address(),false,fileMessage,exported));
    QVERIFY(!bob.saveFile(alice.address(),false,fileMessage,folder.filePath("CON.txt")));
    QVERIFY(!bob.saveFile(alice.address(),false,fileMessage,folder.filePath("name:stream")));
    const auto occupied=folder.filePath("occupied.png");
    QVERIFY(bob.saveFile(alice.address(),false,fileMessage,occupied));
    QFile sentinel(occupied);
    QVERIFY(sentinel.open(QIODevice::WriteOnly|QIODevice::NewOnly));
    QCOMPARE(sentinel.write("existing"),8);
    sentinel.close();
    QTRY_COMPARE(incomingFile.size(),2);
    QCOMPARE(incomingFile.takeLast().at(1).toString(),"blob_export");
    QVERIFY(sentinel.open(QIODevice::ReadOnly));
    QCOMPARE(sentinel.readAll(),"existing");
    QFile damaged(folder.filePath("attachments/"+cut.id+".blob"));
    QVERIFY(damaged.open(QIODevice::ReadWrite));
    QVERIFY(damaged.seek(damaged.size()-1));
    const auto last=damaged.read(1);
    QCOMPARE(last.size(),1);
    QVERIFY(damaged.seek(damaged.size()-1));
    QCOMPARE(damaged.write(QByteArray(1,char(last[0]^1))),1);
    damaged.close();
    const auto rejected=folder.filePath("reject.dat");
    QVERIFY(bob.saveFile(alice.address(),false,fileMessage,rejected));
    QTRY_COMPARE(incomingFile.size(),2);
    QCOMPARE(incomingFile.last().at(1).toString(),"blob_authentication");
    QVERIFY(!QFile::exists(rejected));
    if (qEnvironmentVariableIsSet("CIPHERCHAT_LARGE_ATTACHMENT")) {
        QFile large(folder.filePath("课程-100MiB.dat"));
        const QByteArray block(1024*1024,'z');
        QVERIFY(large.open(QIODevice::WriteOnly));
        for (int i=0;i<100;++i) QCOMPARE(large.write(block),block.size());
        large.close();
        outgoing.clear();
        incomingFile.clear();
        signal.clear();
        qint64 started=-1,latency=-1;
        const auto progress=connect(&alice,&Messenger::fileProgress,this,[&](QString stage,qint64 bytes,qint64){
            if (stage=="upload" && bytes>0 && started<0) {
                started=clock.elapsed();
                alice.send(bob.address(),"during upload");
            }
        });
        const auto arrival=connect(&bob,&Messenger::receivedMessage,this,[&](QString,QString,QString text){
            if (text=="during upload") latency=clock.elapsed()-started;
        });
        clock.restart();
        QVERIFY(alice.sendFile(bob.address(),false,large.fileName()));
        QTRY_VERIFY_WITH_TIMEOUT(latency>=0,15000);
        QVERIFY(outgoing.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(outgoing.size(),1,300000);
        QCOMPARE(outgoing.first().first().toString(),"envelope_attempted");
        const auto duration=clock.elapsed();
        QTRY_COMPARE(signal.size(),2);
        disconnect(progress);
        disconnect(arrival);
        QFile result(folder.filePath("received.dat"));
        clock.restart();
        QVERIFY(bob.saveFile(alice.address(),false,signal.last().at(1).toString(),result.fileName()));
        QTRY_COMPARE_WITH_TIMEOUT(incomingFile.size(),1,300000);
        QCOMPARE(incomingFile.first().first().toString(),"authenticated");
        const auto elapsed=clock.elapsed();
        QVERIFY(result.open(QIODevice::ReadOnly));
        for (int i=0;i<100;++i) QVERIFY(result.read(block.size())==block);
        QVERIFY(result.atEnd());
        qInfo()<<"large-transfer upload-ms"<<duration<<"download-ms"<<elapsed<<"chat-ms"<<latency;
    }

    Messenger carol(folder.filePath("carol"),true);
    QSignalSpy c(&carol,&Messenger::online), closed(&carol,&Messenger::stopped);
    const auto signIn=[&](bool create) {
        carol.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Carol","carol",
                           "synthetic-blob-test-123",create);
    };
    signIn(true);
    QTRY_COMPARE(c.size(),1);
    alice.accountAction("contact",{{"to",carol.address()},{"action","request"}});
    QTRY_COMPARE(accounts.relations(QUuid(carol.address())).value("requests").toArray().size(),1);
    carol.accountAction("contact",{{"to",alice.address()},{"action","accept"}});
    QTRY_VERIFY(alice.accept(carol.address()));
    QTRY_VERIFY(carol.accept(alice.address()));
    const auto digits=carol.number(alice.address());
    QCOMPARE(digits,alice.number(carol.address()));
    QVERIFY(alice.verify(carol.address(),digits));
    QVERIFY(carol.verify(alice.address(),digits));
    QSignalSpy ga(&alice,&Messenger::groupsChanged),gb(&bob,&Messenger::groupsChanged),gc(&carol,&Messenger::groupsChanged);
    const auto current=[](const QSignalSpy &spy) {
        return spy.isEmpty() ? QJsonObject{} : spy.last().first().toJsonArray().at(0).toObject();
    };
    alice.groupAction({},"create",{},"Attachment group");
    QTRY_COMPARE(current(ga).value("epoch"),1);
    const auto room=current(ga).value("room").toString();
    QDeadlineTimer throttle(250);
    QTRY_VERIFY(throttle.hasExpired());
    alice.groupAction(room,"invite",bob.address());
    QTRY_VERIFY(current(gb).value("invited").toBool());
    bob.groupAction(room,"accept");
    QTRY_COMPARE(current(ga).value("epoch"),3);
    throttle=QDeadlineTimer(250);
    QTRY_VERIFY(throttle.hasExpired());
    alice.groupAction(room,"invite",carol.address());
    QTRY_VERIFY(current(gc).value("invited").toBool());
    carol.groupAction(room,"accept");
    QTRY_COMPARE(current(ga).value("epoch"),5);
    QTRY_COMPARE(current(gc).value("epoch"),5);
    const auto snapshot=alice.groupAttachment(room);
    QVERIFY(snapshot);
    QCOMPARE(snapshot->peers.size(),2);
    auto grouped=description;
    grouped.attachment=QUuid::createUuid();
    grouped.blob=QUuid::createUuid();
    const auto sealed=folder.filePath("group-cipher");
    QVERIFY(plain.seek(0));
    Attachment::Key shared;
    QCOMPARE(Attachment::Codec::seal(plain,sealed,grouped,shared),Attachment::Error::Ok);
    carol.logout();
    QTRY_COMPARE(closed.size(),1);
    QVERIFY(upload.upload(grouped.blob,sealed,snapshot->peers,snapshot->context.encode()));
    QTRY_COMPARE(sent.size(),2);
    QVERIFY(sent.at(1).at(1).toString().isEmpty());
    const auto message=alice.sendGroup(room,Attachment::envelope(grouped,shared),{},&snapshot->context);
    QCOMPARE(message,snapshot->context.message.toString(QUuid::WithoutBraces));
    QTRY_COMPARE(bob.groupHistory(room).value("rows").toList().size(),1);
    QCOMPARE(carol.groupHistory(room).value("rows").toList().size(),0);
    signIn(false);
    QTRY_COMPARE(c.size(),2);
    QTRY_COMPARE(carol.groupHistory(room).value("rows").toList().size(),1);
    const auto row=carol.groupHistory(room).value("rows").toList().first().toMap();
    QCOMPARE(row.value("id").toString(),message);
    Attachment::Key groupKey;
    QVERIFY(Attachment::inspect(row.value("body").toString(),incoming,&groupKey));
    QCOMPARE(incoming.blob,grouped.blob);
    BlobTransfer late(carol);
    QSignalSpy fetched(&late,&BlobTransfer::completed);
    const auto fromGroup=folder.filePath("group-download");
    QVERIFY(late.download(incoming.blob,Attachment::Codec::sealedSize(incoming.size),fromGroup));
    QTRY_COMPARE(fetched.size(),1);
    QVERIFY(fetched.at(0).at(1).toString().isEmpty());
    QFile groupBytes(fromGroup),groupOutput(folder.filePath("group-output"));
    QVERIFY(groupBytes.open(QIODevice::ReadOnly));
    QCOMPARE(Attachment::Codec::open(groupBytes,groupOutput.fileName(),incoming,groupKey),Attachment::Error::Ok);
    QVERIFY(groupOutput.open(QIODevice::ReadOnly));
    QCOMPARE(groupOutput.readAll(),content);
    alice.groupAction(room,"remove",carol.address());
    QTRY_COMPARE(current(ga).value("epoch"),6);
    QVERIFY(late.download(incoming.blob,Attachment::Codec::sealedSize(incoming.size),fromGroup));
    QTRY_COMPARE(fetched.size(),2);
    QCOMPARE(fetched.at(1).at(1).toString(),"blob_unavailable");
    QVERIFY(alice.sendGroup(room,"stale attachment envelope",{},&snapshot->context).isEmpty());
    const auto peer=bob.address();
    QSignalSpy ended(&bob,&Messenger::stopped);
    bob.logout();
    QTRY_COMPARE(ended.size(),1);
    holder.reset();
    QVERIFY(damaged.open(QIODevice::ReadWrite));
    QVERIFY(damaged.seek(damaged.size()-1));
    QCOMPARE(damaged.write(last),1);
    damaged.close();
    const auto recovered=folder.filePath("reopened.png");
    QProcess child;
    const auto path2=folder.filePath("bob");
    const QStringList args={"--restore-file",path2,cert+"/ca.pem",QString::number(server.port()),alice.address(),fileMessage,recovered};
    for (const bool crash : {true,false}) {
        auto options=args;
        if (crash) options.append("interrupt");
        child.start(QCoreApplication::applicationFilePath(),options);
        QVERIFY(child.waitForStarted());
        QTRY_COMPARE_WITH_TIMEOUT(child.state(),QProcess::NotRunning,20000);
        QCOMPARE(child.exitCode(),crash ? 17 : 0);
        QCOMPARE(QFile::exists(recovered),!crash);
        QCOMPARE(QFile::exists(path2+".history.sqlite.files/job-ABC123/verified"),crash);
    }
    QFile restored(recovered);
    QVERIFY(restored.open(QIODevice::ReadOnly));
    QCOMPARE(restored.readAll(),content);
    const auto ticket=accounts.recovery("bob");
    QCOMPARE(ticket.size(),24);
    Messenger fresh(folder.filePath("replacement"),true);
    QSignalSpy online(&fresh,&Messenger::online);
    fresh.recoverAccount("127.0.0.1",server.port(),cert+"/ca.pem","bob","synthetic-blob-test-123",
                         QString::fromLatin1(ticket.toBase64()));
    QTRY_COMPARE(online.size(),1);
    QCOMPARE(fresh.address(),peer);
    QTRY_COMPARE(alice.trust(peer),"changed");
    QVERIFY(!alice.sendFile(peer,false,source));
    QVERIFY(!alice.sendFile(room,true,source));
    BlobTransfer denied(fresh);
    QSignalSpy errors(&denied,&BlobTransfer::completed);
    for (auto blob : {description.blob,grouped.blob}) {
        QVERIFY(denied.download(blob,Attachment::Codec::sealedSize(content.size()),rejected));
        QTRY_COMPARE(errors.size(),1);
        QCOMPARE(errors.takeFirst().at(1).toString(),"blob_unavailable");
        QVERIFY(!QFile::exists(rejected));
    }
}

void GroupProof::blobStorage() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto now=QDateTime::currentSecsSinceEpoch();
    const auto owner=QUuid::createUuid(), outsider=QUuid::createUuid(), id=QUuid::createUuid(),
        pending=QUuid::createUuid(), blocked=QUuid::createUuid();
    const QByteArray data(Attachment::Codec::sealedSize(0),'z');
    const auto root=QDir(folder.filePath("attachments"));
    {
        BlobStore store(folder.path());
        QVERIFY(store.ready());
        QCOMPARE(store.begin(owner,id,data.size(),"route",now),QString{});
        QCOMPARE(store.begin(owner,pending,data.size(),"route",now),QString{});
        QCOMPARE(store.begin(owner,blocked,data.size(),"route",now),"blob_quota");
        QCOMPARE(store.append(outsider,id,0,data),"blob_unavailable");
        QVERIFY(!store.cancel(outsider,pending));
        QCOMPARE(store.append(owner,id,0,data),QString{});
        QCOMPARE(store.finish(owner,id,now),QString{});
        QVERIFY(store.cancel(owner,pending));
        QCOMPARE(store.begin(owner,blocked,data.size(),"route",now),QString{});
        QVERIFY(store.sweep(now+BlobStore::timeout));
        QVERIFY(store.pending(owner,blocked,now).owner.isNull());
    }
    const auto orphan=root.filePath(pending.toString(QUuid::WithoutBraces)+".part");
    QFile leftover(orphan);
    QVERIFY(leftover.open(QIODevice::WriteOnly));
    QCOMPARE(leftover.write(data),data.size());
    leftover.close();
    BlobStore restored(folder.path());
    QVERIFY(restored.ready());
    QVERIFY(!QFile::exists(orphan));
    const auto row=restored.lookup(id,now);
    QCOMPARE(row.owner,owner);
    QCOMPARE(restored.read(id,row,0),data);
    QCOMPARE(restored.begin(owner,id,data.size(),"route",now),"blob_conflict");
    const auto name=QUuid::createUuid().toString();
    auto db=QSqlDatabase::addDatabase("QSQLITE",name);
    const auto close=qScopeGuard([&]{ db.close(); db={}; QSqlDatabase::removeDatabase(name); });
    db.setDatabaseName(root.filePath("index.sqlite"));
    QVERIFY(db.open());
    QSqlQuery query(db);
    QVERIFY(query.exec("CREATE TRIGGER deny_blob_insert BEFORE INSERT ON objects BEGIN SELECT RAISE(ABORT,'test'); END"));
    QCOMPARE(restored.begin(owner,pending,data.size(),"route",now),QString{});
    QCOMPARE(restored.append(owner,pending,0,data),QString{});
    QCOMPARE(restored.finish(owner,pending,now),"blob_storage");
    QVERIFY(!QFile::exists(root.filePath(pending.toString(QUuid::WithoutBraces)+".blob")));
    QVERIFY(restored.lookup(pending,now).owner.isNull());
    QVERIFY(query.exec("DROP TRIGGER deny_blob_insert"));
    QCOMPARE(restored.begin(owner,pending,data.size(),"route",now),QString{});
    QVERIFY(restored.cancel(owner,pending));
    QVERIFY(restored.sweep(now+BlobStore::lifetime));
    QVERIFY(restored.lookup(id,now+BlobStore::lifetime).owner.isNull());
}

void GroupProof::managed() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto cert = folder.filePath("cert");
    QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
                               {qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
    const auto path = folder.filePath("accounts.sqlite");
    Accounts accounts(path);
    GroupLedger ledger(path);
    SecureRouter router(path,&accounts,nullptr,&ledger);
    ChatServer server(&router);
    QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString{});
    Messenger alice(folder.filePath("alice")), bob(folder.filePath("bob"));
    QSignalSpy a(&alice,&Messenger::online), b(&bob,&Messenger::online);
    QSignalSpy ga(&alice,&Messenger::groupsChanged), gb(&bob,&Messenger::groupsChanged);
    QSignalSpy notes(&alice,&Messenger::notice);
    alice.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Alice","alice","group-local-test-123",true);
    bob.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Bob","bob","group-local-test-123",true);
    QTRY_COMPARE(a.size(),1);
    QTRY_COMPARE(b.size(),1);
    alice.accountAction("contact",{{"to",bob.address()},{"action","request"}});
    QTRY_VERIFY(accounts.relations(QUuid(bob.address())).value("requests").toArray().size()==1);
    bob.accountAction("contact",{{"to",alice.address()},{"action","accept"}});
    QTRY_VERIFY(accounts.friends(QUuid(alice.address()),QUuid(bob.address())));
    const auto current=[](const QSignalSpy &spy) {
        if (spy.isEmpty()) return QJsonObject{};
        return spy.last().first().toJsonArray().at(0).toObject();
    };
    alice.groupAction({},"create",{},"成员验证");
    QTRY_VERIFY(current(ga).value("joined")==true);
    const auto room = current(ga).value("room").toString();
    alice.groupAction(room,"invite",bob.address());
    QCOMPARE(notes.last().first().toString(),"group_identity_unverified");
    QVERIFY(alice.accept(bob.address()));
    QVERIFY(bob.accept(alice.address()));
    const auto number=alice.number(bob.address());
    QVERIFY(!number.isEmpty());
    QCOMPARE(number,bob.number(alice.address()));
    QVERIFY(alice.verify(bob.address(),number));

    const QDeadlineTimer throttle(250);
    QTRY_VERIFY(throttle.hasExpired());
    alice.groupAction(room,"invite",bob.address());
    QTRY_COMPARE(current(ga).value("epoch"),2);
    bob.listGroups();
    QTRY_VERIFY(gb.size()>=2);
    QVERIFY(current(gb).isEmpty());
    QVERIFY(bob.verify(alice.address(),number));
    bob.syncGroup(room);
    QTRY_COMPARE(current(gb).value("invited"),true);
    bob.groupAction(room,"accept");
    QTRY_COMPARE(current(gb).value("joined"),true);
    alice.syncGroup(room);
    QTRY_COMPARE(current(ga).value("members").toArray().size(),2);
}

void GroupProof::messaging() {
    mark("begin");
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto cert=folder.filePath("cert"), path=folder.filePath("accounts.sqlite");
    QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
                               {qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger ledger(path);
    GroupWire router(path,accounts,spool,ledger);
    ChatServer server(&router);
    QCOMPARE(server.start(cert+"/server.pem",cert+"/server.key",0),QString{});
    QVERIFY(accounts.ready() && spool.ready() && ledger.ready());
    Messenger alice(folder.filePath("alice"),true), bob(folder.filePath("bob"),true);
    auto client=std::make_unique<Messenger>(folder.filePath("carol"),true);
    auto &carol=*client;
    QSignalSpy a(&alice,&Messenger::online), b(&bob,&Messenger::online), c(&carol,&Messenger::online);
    QSignalSpy ga(&alice,&Messenger::groupsChanged), gb(&bob,&Messenger::groupsChanged),
        gc(&carol,&Messenger::groupsChanged);
    const auto password=QStringLiteral("group-synthetic-fixture-123");
    alice.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Alice","alice",password,true);
    bob.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Bob","bob",password,true);
    carol.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Carol","carol",password,true);
    QTRY_COMPARE(a.size(),1);
    QTRY_COMPARE(b.size(),1);
    QTRY_COMPARE(c.size(),1);
    mark("online");
    auto pair=[&](Messenger &sender,Messenger &target) {
        sender.accountAction("contact",{{"to",target.address()},{"action","request"}});
        QTRY_COMPARE(accounts.relations(QUuid(target.address())).value("requests").toArray().size(),1);
        target.accountAction("contact",{{"to",sender.address()},{"action","accept"}});
        QTRY_VERIFY(accounts.friends(QUuid(sender.address()),QUuid(target.address())));
        QTRY_VERIFY(sender.accept(target.address()));
        QTRY_VERIFY(target.accept(sender.address()));
        const auto number=sender.number(target.address());
        QVERIFY(!number.isEmpty());
        QCOMPARE(number,target.number(sender.address()));
        QVERIFY(sender.verify(target.address(),number));
        QVERIFY(target.verify(sender.address(),number));
    };
    pair(alice,bob);
    pair(alice,carol);
    pair(bob,carol);
    auto current=[](const QSignalSpy &spy) {
        return spy.isEmpty() ? QJsonObject{} : spy.last().first().toJsonArray().at(0).toObject();
    };
    alice.groupAction({},"create",{},"正式三人群");
    QTRY_VERIFY(current(ga).value("joined")==true);
    const auto room=current(ga).value("room").toString();
    QDeadlineTimer throttle(250);
    QTRY_VERIFY(throttle.hasExpired());
    alice.groupAction(room,"invite",bob.address());
    QTRY_VERIFY(current(gb).value("invited")==true);
    bob.groupAction(room,"accept");
    QTRY_COMPARE(current(ga).value("epoch"),3);
    static QUuid delayed;
    static bool expired;
    expired=false;
    router.delay=qEnvironmentVariableIntValue("CIPHERCHAT_DELAY_CLAIM")==1;
    probe::sink=[](const char *stage,const Device::Group &,const QUuid &id,const QUuid &,qint64) {
        if (QByteArrayView(stage)=="client.expired" && id==delayed) expired=true;
    };
    const auto cleanup=qScopeGuard([]{probe::sink=nullptr;});
    const auto beforeCarol=alice.sendGroup(room,"Carol 加入前的正文");
    QVERIFY(!beforeCarol.isEmpty());
    if (router.delay) {
        QTRY_COMPARE(router.waiting.size(),1);
        delayed=QUuid(router.waiting.first().second.fields.value("id").toString());
        QVERIFY(!delayed.isNull());
        QTRY_VERIFY_WITH_TIMEOUT(expired,10000);
        QVERIFY(bob.groupHistory(room).value("rows").toList().isEmpty());
        router.delay=false;
        router.release();
    }
    QTRY_COMPARE(bob.groupHistory(room).value("rows").toList().size(),1);
    const auto prior=[&] {
        const auto row=alice.groupHistory(room).value("rows").toList().value(0).toMap();
        return row.value("targets").toList().value(0).toMap().value("progress").toInt();
    };
    QTRY_COMPARE(prior(),2);
    mark("delivered");
    const auto confirmed=current(ga).value("epoch").toInteger();
    const auto repeated=alice.resendGroup(room,confirmed,"Carol 加入前的正文",{});
    QVERIFY(!repeated.isEmpty() && repeated!=beforeCarol);
    QTRY_COMPARE(bob.groupHistory(room).value("rows").toList().size(),2);
    QTRY_COMPARE(alice.groupHistory(room).value("rows").toList().value(1).toMap()
                 .value("targets").toList().value(0).toMap().value("progress").toInt(),2);
    QVERIFY(alice.groupClear(room));
    QVERIFY(bob.groupClear(room));
    throttle=QDeadlineTimer(250);
    QTRY_VERIFY(throttle.hasExpired());
    alice.groupAction(room,"invite",carol.address());
    QTRY_VERIFY(current(gc).value("invited")==true);
    carol.groupAction(room,"accept");
    QTRY_COMPARE(current(ga).value("members").toArray().size(),3);
    QTRY_COMPARE(current(gb).value("epoch"),5);
    auto rows=[&](Messenger &client) { return client.groupHistory(room).value("rows").toList(); };
    QVERIFY(rows(carol).isEmpty());
    {
        QSignalSpy rejected(&alice,&Messenger::notice);
        QVERIFY(alice.resendGroup(room,confirmed,"不应发送的内容",{}).isEmpty());
        QCOMPARE(rejected.size(),1);
        QCOMPARE(rejected.first().first().toString(),"group_epoch_mismatch");
        QVERIFY(rows(alice).isEmpty());
    }
    auto delivered=[&](Messenger &client,int index,int progress=2) {
        const auto targets=rows(client).value(index).toMap().value("targets").toList();
        return targets.size()==2 && std::all_of(targets.cbegin(),targets.cend(),[&](const auto &row) {
            return row.toMap().value("progress").toInt()==progress;
        });
    };
    const auto body=QStringLiteral("大家好 🔒")+" "+QString(3000,'x');
    const auto first=alice.sendGroup(room,body);
    QVERIFY(!first.isEmpty());
    QTRY_COMPARE(rows(bob).size(),1);
    QTRY_COMPARE(rows(carol).size(),1);
    QCOMPARE(rows(bob).first().toMap().value("id").toString(),first);
    QCOMPARE(rows(carol).first().toMap().value("body").toString(),body);
    QTRY_VERIFY(delivered(alice,0));
    const auto second=bob.sendGroup(room,"收到中文与 Emoji 👍",first);
    QVERIFY(!second.isEmpty());
    QTRY_COMPARE(rows(alice).size(),2);
    QTRY_COMPARE(rows(carol).size(),2);
    QCOMPARE(rows(carol).last().toMap().value("reply").toString(),first);
    QTRY_VERIFY(delivered(bob,1));
    bob.groupSeen(room);
    carol.groupSeen(room);
    QTRY_VERIFY(delivered(alice,0,3));
    mark("read");

    const auto carolId=carol.address();
    QSignalSpy closed(&carol,&Messenger::stopped);
    carol.logout();
    QTRY_COMPARE(closed.size(),1);
    client.reset();
    const auto connection=QUuid::createUuid().toString();
    auto db=QSqlDatabase::addDatabase("QSQLITE",connection);
    const auto remove=qScopeGuard([&] { db.close(); db={}; QSqlDatabase::removeDatabase(connection); });
    db.setDatabaseName(path);
    QVERIFY(db.open());
    QSqlQuery query(db);
    const auto filter=QString::fromLatin1(QUuid(carolId).toRfc4122().toHex());
    QVERIFY(query.exec("CREATE TRIGGER force_drop BEFORE INSERT ON envelopes WHEN NEW.recipient=X'"+filter+
                       "' BEGIN SELECT RAISE(ABORT,'test queue rollback'); END"));
    QSignalSpy errors(&alice,&Messenger::notice);
    const auto third=alice.sendGroup(room,"一个目标先收，另一个保留原密文");
    QVERIFY(!third.isEmpty());
    QTRY_COMPARE(rows(bob).size(),3);
    QTRY_VERIFY(std::any_of(errors.cbegin(),errors.cend(),[](const auto &row) { return row.first()=="spool_storage"; }));
    auto target=[&](int index,const QString &who) {
        for (const auto &item : rows(alice).value(index).toMap().value("targets").toList()) {
            const auto row=item.toMap();
            if (row.value("account")==who) return row;
        }
        return QVariantMap{};
    };
    QTRY_COMPARE(target(2,bob.address()).value("progress").toInt(),2);
    QCOMPARE(target(2,carolId).value("progress").toInt(),0);
    const auto retry=target(2,carolId).value("id").toString();
    QVERIFY(!retry.isEmpty());
    QVERIFY(QFile::copy(folder.filePath("alice"),folder.filePath("inspection")));
    Device snapshot(folder.filePath("inspection"));
    QVERIFY(snapshot.ready());
    const auto saved=snapshot.pending().value(retry).toObject().value("cipher").toString();
    QVERIFY(!saved.isEmpty());
    QVERIFY(spool.fetch(QUuid(carolId),QDateTime::currentSecsSinceEpoch()).isEmpty());
    QVERIFY(query.exec("DROP TRIGGER force_drop"));
    QVERIFY(alice.retryGroup(retry));
    const auto queued=[&]{ return spool.fetch(QUuid(carolId),QDateTime::currentSecsSinceEpoch()); };
    QTRY_COMPARE(queued().size(),1);
    QCOMPARE(queued().first().id,QUuid(retry));
    QCOMPARE(queued().first().cipher.toBase64(),saved.toLatin1());
    QTRY_COMPARE(target(2,carolId).value("progress").toInt(),1);
    QVERIFY(alice.retryGroup(retry));
    QTRY_COMPARE(queued().size(),1);
    QCOMPARE(rows(bob).size(),3);
    Messenger restored(folder.filePath("carol"),true);
    QSignalSpy connected(&restored,&Messenger::online);
    restored.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Carol","carol",password,false);
    QTRY_COMPARE(connected.size(),1);
    QTRY_COMPARE(rows(restored).size(),3);
    QCOMPARE(rows(restored).last().toMap().value("id").toString(),third);
    QTRY_VERIFY(delivered(alice,2));
    mark("reconnected");
    QCOMPARE(restored.groupHistory(room,0,"一个目标").value("rows").toList().size(),1);

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(!file.readAll().contains(QStringLiteral("一个目标先收").toUtf8()));
    QFile history(folder.filePath("carol.history.sqlite"));
    QVERIFY(history.open(QIODevice::ReadOnly));
    QVERIFY(!history.readAll().contains(QStringLiteral("一个目标先收").toUtf8()));

    QSignalSpy loggedOut(&restored,&Messenger::stopped);
    restored.logout();
    QTRY_COMPARE(loggedOut.size(),1);
    QVERIFY(!alice.sendGroup(room,"过期用例").isEmpty());
    QTRY_COMPARE(target(3,carolId).value("progress").toInt(),1);
    const auto expiry=target(3,carolId).value("id").toString();
    query.prepare("UPDATE envelopes SET expiry=0 WHERE message=? AND recipient=?");
    query.addBindValue(QUuid(expiry).toRfc4122());
    query.addBindValue(QUuid(carolId).toRfc4122());
    QVERIFY(query.exec() && query.numRowsAffected()==1);
    QVERIFY(router.router.sweep(QDateTime::currentSecsSinceEpoch()));
    QTRY_COMPARE(target(3,carolId).value("progress").toInt(),-1);
    QTRY_COMPARE(target(3,bob.address()).value("progress").toInt(),2);
    QVERIFY(!alice.retryGroup(expiry));
    mark("expired");

    QVERIFY(!alice.sendGroup(room,"离群后不可再交给旧目标").isEmpty());
    QTRY_COMPARE(target(4,carolId).value("progress").toInt(),1);
    const auto revoked=target(4,carolId).value("id").toString();
    router.hold="Bob";
    QSignalSpy stale(&bob,&Messenger::notice);
    const auto raced=bob.sendGroup(room,"与成员变更同时发送的旧版本");
    QVERIFY(!raced.isEmpty());
    QTRY_COMPARE(router.waiting.size(),2);
    alice.groupAction(room,"remove",carolId);
    QTRY_COMPARE(current(ga).value("members").toArray().size(),2);
    router.release();
    QTRY_VERIFY(std::any_of(stale.cbegin(),stale.cend(),[](const auto &row) {
        return row.first()=="group_epoch_mismatch";
    }));
    QTRY_COMPARE(target(4,carolId).value("progress").toInt(),-3);
    QCOMPARE(spool.status(QUuid(alice.address()),QUuid(carolId),QUuid(revoked)).value,"group_revoked");
    QVERIFY(spool.fetch(QUuid(carolId),QDateTime::currentSecsSinceEpoch()).isEmpty());
    QCOMPARE(rows(restored).size(),3);
    QSignalSpy removedRooms(&restored,&Messenger::groupsChanged);
    restored.loginAccount("127.0.0.1",server.port(),cert+"/ca.pem","Carol","carol",password,false);
    QTRY_COMPARE(connected.size(),2);
    QTRY_COMPARE(current(removedRooms).value("epoch"),current(ga).value("epoch"));
    QVERIFY(!current(removedRooms).value("joined").toBool());
    QVERIFY(restored.sendGroup(room,"已移除成员试图发送").isEmpty());
    QSignalSpy direct(&bob,&Messenger::received);
    QVERIFY(!alice.sendGroup(room,"成员变更后").isEmpty());
    QTRY_COMPARE(rows(bob).size(),7);
    QCOMPARE(rows(alice).last().toMap().value("targets").toList().size(),1);
    QCOMPARE(direct.size(),0);
    alice.send(bob.address(),"private regression");
    QTRY_COMPARE(direct.size(),1);
    QCOMPARE(rows(bob).size(),7);
    const auto simultaneousA=alice.sendGroup(room,"Alice 发起并行消息");
    const auto simultaneousB=bob.sendGroup(room,"Bob 同时发出");
    QVERIFY(!simultaneousA.isEmpty() && !simultaneousB.isEmpty());
    QTRY_COMPARE(rows(alice).size(),8);
    QTRY_COMPARE(rows(bob).size(),9);
    mark("parallel");
    const auto oldBob=bob.address();
    QSignalSpy oldClosed(&bob,&Messenger::stopped);
    bob.logout();
    QTRY_COMPARE(oldClosed.size(),1);
    const auto code=accounts.recovery("bob");
    QVERIFY(!code.isEmpty());
    Messenger replacement(folder.filePath("bob-new"),true);
    QSignalSpy newLogin(&replacement,&Messenger::online), newRooms(&replacement,&Messenger::groupsChanged);
    replacement.recoverAccount("localhost",server.port(),cert+"/ca.pem","bob",password,QString::fromLatin1(code.toBase64()));
    QTRY_COMPARE(newLogin.size(),1);
    QCOMPARE(replacement.address(),oldBob);
    QTRY_COMPARE(alice.trust(oldBob),"changed");
    QVERIFY(alice.sendGroup(room,"禁止静默使用新设备").isEmpty());
    QVERIFY(alice.replace(oldBob));
    QTRY_VERIFY(replacement.accept(alice.address()));
    const auto newNumber=alice.number(oldBob);
    QVERIFY(!newNumber.isEmpty());
    QCOMPARE(replacement.number(alice.address()),newNumber);
    QVERIFY(replacement.verify(alice.address(),newNumber));
    QVERIFY(alice.verify(oldBob,newNumber));
    alice.groupAction(room,"replace",oldBob);
    QTRY_VERIFY(current(newRooms).value("joined").toBool());
    QVERIFY(rows(replacement).isEmpty());
    const auto afterRecovery=alice.sendGroup(room,"新身份核验后的第一条群消息");
    QVERIFY(!afterRecovery.isEmpty());
    QTRY_COMPARE(rows(replacement).size(),1);
    QCOMPARE(rows(replacement).first().toMap().value("id").toString(),afterRecovery);
    bob.loginAccount("localhost",server.port(),cert+"/ca.pem","Bob","bob",password,false);
    QTRY_COMPARE(oldClosed.size(),2);
    QVERIFY(bob.sendGroup(room,"已被替换的旧设备").isEmpty());
    mark("replaced");
    const auto profile=accounts.profile(QUuid(alice.address()));
    const GroupMember owner{QUuid(alice.address()),profile.value("device").toInt(),profile.value("generation").toInteger(),
                            QByteArray::fromBase64(profile.value("key").toString().toLatin1())};
    const auto epoch=current(ga).value("epoch").toInteger();
    const auto page=ledger.page(owner,QUuid(room),epoch-1);
    QCOMPARE(page.rows.size(),1);
    const auto tail=GroupEvent::decode(page.rows.first().toArray());
    QVERIFY(tail);
    Client unauthorized, added;
    GroupEvent insert{QUuid(room),epoch+1,tail->hash(),unauthorized.identity,"invite",added.identity,{},{},{}};
    insert.signature=unauthorized.crypto.sign(insert.digest()).data;
    router.forged="Bob";
    router.fiction=insert.encode();
    replacement.syncGroup(room);
    QTRY_VERIFY(current(newRooms).value("blocked").toBool());
    QCOMPARE(current(newRooms).value("epoch").toInteger(),epoch);
    router.rollback="Alice";
    alice.syncGroup(room);
    QTRY_VERIFY(current(ga).value("blocked").toBool());
    QVERIFY(alice.sendGroup(room,"收到回滚信息后不能发出").isEmpty());
    QCOMPARE(rows(alice).size(),9);
    mark("blocked");
}

void GroupProof::migration() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const QUuid owner(QStringLiteral("3d2bcbe9-4ba9-4679-ab91-c43f062b8365"));
    const auto peer=QStringLiteral("b2b8f101-1ad9-4867-a11a-eb1720e21aad");
    const auto id=QStringLiteral("52beeb05-7815-4553-ab66-062a399f439c");
    const auto path=folder.filePath("history.sqlite");
    const auto fixture=qEnvironmentVariable("CIPHERCHAT_V051_FIXTURE");
    if (!fixture.isEmpty()) {
        QVERIFY(QFile::copy(fixture,path));
        QVERIFY(QFile::copy(fixture+".key",path+".key"));
    } else {
        History legacy(path,owner);
        QVERIFY(legacy.ready());
        QVERIFY(legacy.put(peer,id,false,"legacy private fixture"));
    }
    const auto connection=QUuid::createUuid().toString();
    auto db=QSqlDatabase::addDatabase("QSQLITE",connection);
    const auto removal=qScopeGuard([&] { db.close(); db={}; QSqlDatabase::removeDatabase(connection); });
    db.setDatabaseName(path);
    QVERIFY(db.open());
    QSqlQuery query(db);
    if (fixture.isEmpty()) {
        QVERIFY(query.exec("DROP TABLE room_delivery"));
        QVERIFY(query.exec("DROP TABLE room_history"));
        QVERIFY(query.exec("DROP TABLE room_settings"));
    }
    QVERIFY(query.exec("SELECT count(*) FROM sqlite_master WHERE name LIKE 'room_%'") && query.next());
    QCOMPARE(query.value(0).toInt(),0);
    query.finish();
    QVERIFY(query.exec("BEGIN IMMEDIATE"));
    {
        History locked(path,owner);
        QVERIFY(!locked.ready());
    }
    QVERIFY(query.exec("ROLLBACK"));
    QVERIFY(query.exec("SELECT count(*) FROM sqlite_master WHERE name LIKE 'room_%'") && query.next());
    QCOMPARE(query.value(0).toInt(),0);
    query.finish();
    const auto room=QUuid::createUuid();
    const auto label=room.toString(QUuid::WithoutBraces);
    {
        History history(path,owner);
        QVERIFY(history.ready());
        const auto previous=history.page(peer,0).value("rows").toList();
        QCOMPARE(previous.size(),1);
        QCOMPARE(previous.first().toMap().value("body").toString(),"legacy private fixture");
        for (int i=0;i<61;++i) {
            const Device::Group group{room,QUuid::createUuid(),1,QByteArray(32,'t')};
            QVERIFY(history.groupPut(group,peer,QUuid::createUuid().toString(QUuid::WithoutBraces),
                                    "group synthetic "+QString::number(i),id));
        }
        const auto page=history.groupPage(label,0);
        QCOMPARE(page.value("rows").toList().size(),60);
        QCOMPARE(history.groupPage(label,page.value("next").toLongLong()).value("rows").toList().size(),1);
        QVERIFY(history.groupSettings(label,true,true));
        Client client;
        const Device::Group outgoing{room,QUuid::createUuid(),1,QByteArray(32,'f')};
        const auto delivery=QUuid::createUuid().toString(QUuid::WithoutBraces);
        QCOMPARE(history.groupCreate(outgoing,"clear outgoing fixture",{},
                                     QJsonArray{QJsonValue(QJsonArray{delivery,client.identity.encode()})}),
                 History::Draft::Saved);
        const auto sent=outgoing.message.toString(QUuid::WithoutBraces);
        const auto selected=history.groupPage(label,0,{},sent).value("rows").toList();
        QCOMPARE(selected.size(),1);
        QCOMPARE(selected.first().toMap().value("id").toString(),sent);
        QVERIFY(selected.first().toMap().value("mine").toBool());
        QVERIFY(history.groupPage(label,0,{},"bad").value("error").toBool());
        const auto incoming=page.value("rows").toList().first().toMap().value("id").toString();
        QVERIFY(!incoming.isEmpty());
        QVERIFY(history.groupPage(label,0,{},incoming).value("rows").toList().isEmpty());
        QVERIFY(history.groupClear(label));
        QVERIFY(history.groupPage(label,0,{},sent).value("rows").toList().isEmpty());
        QCOMPARE(history.groupPending().size(),1);
        QVERIFY(history.groupOriginal(outgoing,delivery,client.identity));
        QVERIFY(history.groupProgress(outgoing,delivery,client.identity.account.toString(QUuid::WithoutBraces),2));
        QVERIFY(history.groupOriginal(outgoing,delivery,client.identity));
        QVERIFY(history.groupPending().isEmpty());
        QVERIFY(query.exec("SELECT hidden,length(cipher) FROM room_history WHERE sender='"+owner.toString(QUuid::WithoutBraces)+"'"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(),2);
        QVERIFY(query.value(1).toInt()>0);
        query.finish();
        for (int i=0;i<61;++i) {
            const Device::Group group{room,QUuid::createUuid(),1,QByteArray(32,'t')};
            QVERIFY(history.groupPut(group,peer,QUuid::createUuid().toString(QUuid::WithoutBraces),
                                     "group synthetic "+QString::number(i),id));
        }
    }
    {
        History history(path,owner);
        QVERIFY(history.ready());
        QCOMPARE(history.groupSummary().value(label).toMap().value("unread").toInt(),61);
        QVERIFY(history.groupSummary().value(label).toMap().value("muted").toBool());
        QCOMPARE(history.groupPage(label,0,"synthetic 10").value("rows").toList().size(),1);
        QVERIFY(query.exec("UPDATE room_history SET cipher=X'00' WHERE seq=(SELECT MAX(seq) FROM room_history)"));
        QVERIFY(history.groupPage(label,0).value("error").toBool());
        QVERIFY(history.groupClear(label));
        QVERIFY(history.groupPage(label,0).value("rows").toList().isEmpty());
        QCOMPARE(history.page(peer,0).value("rows").toList().size(),1);
    }
}

void GroupProof::restartDelivery() {
    mark("begin");
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const auto cert=folder.filePath("cert"), path=folder.filePath("accounts.sqlite");
    QProcess generator;
    generator.start(qEnvironmentVariable("CERT_PYTHON"),{qEnvironmentVariable("CERT_SCRIPT"),cert});
    QVERIFY(generator.waitForFinished(30000) && generator.exitCode()==0);
    Accounts accounts(path);
    Spool spool(path);
    GroupLedger ledger(path);
    GroupWire router(path,accounts,spool,ledger);
    auto server=std::make_unique<ChatServer>(&router);
    QCOMPARE(server->start(cert+"/server.pem",cert+"/server.key",0),QString{});
    const auto port=server->port();
    const auto alicePath=folder.filePath("alice"), bobPath=folder.filePath("bob");
    const auto password=QStringLiteral("group-crash-synthetic-123");
    auto alice=std::make_unique<Messenger>(alicePath,true), bob=std::make_unique<Messenger>(bobPath,true);
    QSignalSpy a(alice.get(),&Messenger::online), b(bob.get(),&Messenger::online);
    QSignalSpy ga(alice.get(),&Messenger::groupsChanged), gb(bob.get(),&Messenger::groupsChanged);
    alice->loginAccount("localhost",port,cert+"/ca.pem","Alice","alice",password,true);
    bob->loginAccount("localhost",port,cert+"/ca.pem","Bob","bob",password,true);
    QTRY_COMPARE(a.size(),1);
    QTRY_COMPARE(b.size(),1);
    mark("online");
    const auto sender=alice->address(), recipient=bob->address();
    alice->accountAction("contact",{{"to",recipient},{"action","request"}});
    QTRY_COMPARE(accounts.relations(QUuid(recipient)).value("requests").toArray().size(),1);
    bob->accountAction("contact",{{"to",sender},{"action","accept"}});
    QTRY_VERIFY(alice->accept(recipient));
    QTRY_VERIFY(bob->accept(sender));
    const auto number=alice->number(recipient);
    QCOMPARE(bob->number(sender),number);
    QVERIFY(alice->verify(recipient,number));
    QVERIFY(bob->verify(sender,number));
    const auto current=[](const QSignalSpy &spy) {
        return spy.isEmpty() ? QJsonObject{} : spy.last().first().toJsonArray().at(0).toObject();
    };
    alice->groupAction({},"create",{},"Restart fixture");
    QTRY_VERIFY(current(ga).value("joined").toBool());
    const auto room=current(ga).value("room").toString();
    alice->groupAction(room,"invite",recipient);
    QTRY_VERIFY(current(gb).value("invited").toBool());
    bob->groupAction(room,"accept");
    QTRY_VERIFY(current(ga).value("canSend").toBool());
    QSignalSpy astop(alice.get(),&Messenger::stopped), bstop(bob.get(),&Messenger::stopped);
    alice->logout();
    bob->logout();
    QTRY_COMPARE(astop.size(),1);
    QTRY_COMPARE(bstop.size(),1);
    alice.reset();
    bob.reset();
    router.hold="Alice";
    QProcess child;
    child.start(QCoreApplication::applicationFilePath(),
                {"--group-crash-sender",alicePath,cert+"/ca.pem",QString::number(port),room});
    QVERIFY(child.waitForStarted());
    QTRY_VERIFY(router.waiting.size()==1 || child.state()==QProcess::NotRunning);
    QCOMPARE(router.waiting.size(),1);
    const auto original=router.waiting.first().second.fields;
    const auto delivery=QUuid(original.value("id").toString());
    QVERIFY(!delivery.isNull());
    QVERIFY(spool.fetch(QUuid(recipient),QDateTime::currentSecsSinceEpoch()).isEmpty());
    child.kill();
    QVERIFY(child.waitForFinished() && child.exitStatus()==QProcess::CrashExit);
    QTRY_VERIFY(router.waiting.first().first.isNull());
    mark("sender-stop");
    router.waiting.clear();

    alice=std::make_unique<Messenger>(alicePath,true);
    QSignalSpy resumed(alice.get(),&Messenger::online);
    alice->loginAccount("localhost",port,cert+"/ca.pem","Alice","alice",password,false);
    QTRY_COMPARE(resumed.size(),1);
    QTRY_COMPARE(router.waiting.size(),1);
    QCOMPARE(router.waiting.first().second.fields,original);
    router.release();
    QTRY_COMPARE(spool.status(QUuid(sender),QUuid(recipient),delivery).value,"queued");
    mark("queued");
    QSignalSpy closed(alice.get(),&Messenger::stopped);
    alice->logout();
    QTRY_COMPARE(closed.size(),1);
    alice.reset();
    server.reset();

    QProcess process;
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("CIPHERCHAT_SERVER_DATA",folder.path());
    process.setProcessEnvironment(env);
    process.setProgram(qEnvironmentVariable("GROUP_SERVER"));
    process.setArguments({cert+"/server.pem",cert+"/server.key",QString::number(port)});
    auto listening=[&] {
        process.start();
        if (!process.waitForStarted()) return false;
        return QTest::qWaitFor([&] {
            QTcpSocket probe;
            probe.connectToHost("127.0.0.1",port);
            return probe.waitForConnected(30);
        },5000);
    };
    QVERIFY(listening());
    process.kill();
    QVERIFY(process.waitForFinished() && process.exitStatus()==QProcess::CrashExit);
    QVERIFY(listening());
    mark("server-restart");
    bob=std::make_unique<Messenger>(bobPath,true);
    alice=std::make_unique<Messenger>(alicePath,true);
    QSignalSpy live(bob.get(),&Messenger::online);
    bob->loginAccount("localhost",port,cert+"/ca.pem","Bob","bob",password,false);
    QTRY_COMPARE(live.size(),1);
    QTRY_COMPARE(bob->groupHistory(room).value("rows").toList().size(),1);
    QCOMPARE(bob->groupHistory(room).value("rows").toList().first().toMap().value("body").toString(),
             "group crash fixture");
    alice->loginAccount("localhost",port,cert+"/ca.pem","Alice","alice",password,false);
    const auto progress=[&] {
        const auto row=alice->groupHistory(room).value("rows").toList().value(0).toMap();
        return row.value("targets").toList().value(0).toMap().value("progress").toInt();
    };
    QTRY_COMPARE(progress(),2);
    mark("recovered");
    QCOMPARE(bob->groupHistory(room).value("rows").toList().size(),1);
    process.kill();
    QVERIFY(process.waitForFinished());
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if ((args.size()==8 || args.size()==9) && args[1]=="--restore-file") {
        Messenger client(args[2],true);
        if (args.size()==9) {
            // 合成解密后的临时文件，模拟交付之前进程退出。
            const auto dir=args[2]+".history.sqlite.files/job-ABC123";
            if (!QDir().mkpath(dir)) return 5;
            QFile staging(dir+"/verified");
            if (!staging.open(QIODevice::WriteOnly|QIODevice::NewOnly) ||
                staging.write("fixture")!=7 || !staging.flush()) return 6;
            std::_Exit(17);
        }
        QObject::connect(&client,&Messenger::online,&app,[&]{
            if (!client.saveFile(args[5],false,args[6],args[7])) app.exit(2);
        });
        QObject::connect(&client,&Messenger::fileComplete,&app,[&](QString stage,QString error){
            app.exit(stage=="authenticated" && error.isEmpty() ? 0 : 3);
        });
        QTimer::singleShot(15000,&app,[&]{ app.exit(4); });
        client.loginAccount("127.0.0.1",args[4].toUShort(),args[3],"Bob","bob","synthetic-blob-test-123",false);
        return app.exec();
    }
    if (args.size()==6 && args[1]=="--group-crash-sender") {
        Messenger client(args[2],true);
        const auto room=args[5];
        bool sent=false;
        QObject::connect(&client,&Messenger::groupsChanged,&app,[&](const QJsonArray &rows){
            for (const auto &value : rows) {
                const auto row=value.toObject();
                if (sent || row.value("room")!=room || !row.value("canSend").toBool()) continue;
                sent=true;
                if (client.sendGroup(room,"group crash fixture").isEmpty()) app.exit(3);
            }
        });
        QTimer::singleShot(20000,&app,[&]{ app.exit(4); });
        client.loginAccount("localhost",args[4].toUShort(),args[3],"Alice","alice","group-crash-synthetic-123",false);
        return app.exec();
    }
    GroupProof test;
    return QTest::qExec(&test,argc,argv);
}
#include "groups.moc"
