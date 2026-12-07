#include "engine.h"
#include <QtTest>
#include <array>
#include <memory>

class Crypto : public QObject {
    Q_OBJECT
    using Role = CryptoEngine::Role;
    using Error = CryptoEngine::Error;
    std::unique_ptr<CryptoEngine> alice;
    std::unique_ptr<CryptoEngine> bob;

private slots:
    void init() {
        alice = std::make_unique<CryptoEngine>(Role::Alice);
        bob = std::make_unique<CryptoEngine>(Role::Bob);
        auto a = alice->identity();
        auto b = bob->identity();
        QVERIFY(a.ok() && b.ok() && !a.data.isEmpty() && a.data != b.data);
        QVERIFY(alice->trust(b.data).ok());
        QVERIFY(bob->trust(a.data).ok());
        auto bundle = bob->bundle();
        QVERIFY(bundle.ok());
        QVERIFY(alice->establish(bundle.data).ok());
    }
    void exchange() {
        const QByteArray first("A\0B", 3);
        auto cipher = alice->encrypt(first);
        QVERIFY(cipher.ok());
        QCOMPARE(cipher.data.front(), char(3));
        auto plain = bob->decrypt(cipher.data);
        QVERIFY(plain.ok());
        QCOMPARE(plain.data, first);
        auto reply = bob->encrypt("reply");
        QVERIFY(reply.ok());
        QCOMPARE(reply.data.front(), char(2));
        QCOMPARE(alice->decrypt(reply.data).data, "reply");
        std::array<QByteArray, 5> messages;
        for (int i = 0; i < int(messages.size()); ++i) {
            auto message = alice->encrypt(QByteArray::number(i));
            QVERIFY(message.ok());
            messages[i] = message.data;
        }
        for (int i : {4, 0, 3, 1, 2}) {
            auto message = bob->decrypt(messages[i]);
            QVERIFY(message.ok());
            QCOMPARE(message.data, QByteArray::number(i));
        }
    }
    void tamper() {
        auto message = alice->encrypt("original");
        QVERIFY(message.ok());
        auto damaged = message.data;
        damaged[damaged.size() / 2] ^= 1;
        auto rejected = bob->decrypt(damaged);
        QVERIFY(!rejected.ok() && rejected.data.isEmpty());
        QCOMPARE(bob->decrypt(message.data).data, "original");
        auto replay = bob->decrypt(message.data);
        QCOMPARE(replay.error, Error::Duplicate);
        QVERIFY(replay.data.isEmpty());
    }
    void identity() {
        CryptoEngine other(Role::Bob);
        QCOMPARE(alice->trust(other.identity().data).error, Error::Identity);
        QCOMPARE(alice->establish(other.bundle().data).error, Error::Identity);
        QCOMPARE(bob->decrypt(alice->encrypt("trusted").data).data, "trusted");
    }
    void recovery() {
        auto old = alice->encrypt("before");
        QVERIFY(old.ok());
        QCOMPARE(bob->decrypt(old.data).data, "before");
        auto a = alice->save();
        auto b = bob->save();
        QVERIFY(a.ok() && b.ok());
        alice.reset();
        bob.reset();
        alice = std::make_unique<CryptoEngine>(Role::Alice);
        bob = std::make_unique<CryptoEngine>(Role::Bob);
        QVERIFY(alice->restore(a.data).ok());
        QVERIFY(bob->restore(b.data).ok());
        QCOMPARE(bob->decrypt(old.data).error, Error::Duplicate);
        QCOMPARE(alice->decrypt(bob->encrypt("after").data).data, "after");
        QCOMPARE(bob->decrypt(alice->encrypt("again").data).data, "again");
    }
};

QTEST_APPLESS_MAIN(Crypto)
#include "crypto.moc"
