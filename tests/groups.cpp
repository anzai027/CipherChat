#include "groups.h"
#include "engine.h"

#include <QTest>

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

QTEST_GUILESS_MAIN(GroupProof)
#include "groups.moc"
