#include "groupbook.h"
#include "engine.h"
#include "device.h"

#include <QTest>
#include <QTemporaryDir>
#include <QFile>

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
private slots:
    void roles();
    void chain();
    void identity();
    void restart();
    void fanout();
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
    QVERIFY(!sender.openGroup(bob,receipt.id,wrong,receipt.cipher,result).ok());
    QVERIFY(sender.openGroup(bob,receipt.id,group,receipt.cipher,result).ok());
    QCOMPARE(result.original,serial);
    QVERIFY(result.delivered && sender.retryGroup(bob,serial,group).isEmpty());
    QCOMPARE(sender.retryGroup(clara.address(),other,group),second);
    QCOMPARE(clara.openGroup(alice,other,group,second,result).data,body);
}

QTEST_GUILESS_MAIN(GroupProof)
#include "groups.moc"
