#include "engine.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QtTest>
#include <array>
#include <cstdio>
#include <memory>

// 子进程只在匿名管道中传递本次测试的快照。
static int checkpoint(bool save) {
    CryptoEngine alice(CryptoEngine::Role::Alice), bob(CryptoEngine::Role::Bob);
    QFile pipe;
    if (save) {
        if (!alice.trust(bob.identity().data).ok() || !bob.trust(alice.identity().data).ok()
            || !alice.establish(bob.bundle().data).ok()) return 1;
        auto old = alice.encrypt("before");
        if (!old.ok() || bob.decrypt(old.data).data != "before") return 2;
        auto a = alice.save();
        auto b = bob.save();
        if (!a.ok() || !b.ok() || !pipe.open(stdout, QIODevice::WriteOnly)) return 3;
        QJsonArray snapshots{QString::fromLatin1(a.data.toBase64()),
                             QString::fromLatin1(b.data.toBase64()),
                             QString::fromLatin1(old.data.toBase64())};
        auto bytes = QJsonDocument(snapshots).toJson(QJsonDocument::Compact);
        return pipe.write(bytes) == bytes.size() && pipe.flush() ? 0 : 4;
    }
    if (!pipe.open(stdin, QIODevice::ReadOnly)) return 5;
    auto snapshots = QJsonDocument::fromJson(pipe.readAll()).array();
    if (snapshots.size() != 3) return 6;
    auto unpack = [&](int i) { return QByteArray::fromBase64(snapshots[i].toString().toLatin1()); };
    if (!alice.restore(unpack(0)).ok() || !bob.restore(unpack(1)).ok()) return 7;
    if (bob.decrypt(unpack(2)).error != CryptoEngine::Error::Duplicate) return 8;
    if (alice.decrypt(bob.encrypt("after").data).data != "after") return 9;
    return bob.decrypt(alice.encrypt("again").data).data == "again" ? 0 : 10;
}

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
    void contacts() {
        CryptoEngine a(Role::Alice), b(Role::Alice), c(Role::Alice);
        CryptoEngine::Endpoint x{QUuid::createUuid(), 3}, y{QUuid::createUuid(), 4}, z{QUuid::createUuid(), 5};
        QVERIFY(a.select(x, y).ok() && b.select(y, x).ok());
        QVERIFY(a.trust(b.identity().data).ok() && b.trust(a.identity().data).ok());
        const auto number = a.fingerprint();
        QVERIFY(number.ok());
        QCOMPARE(number.data.size(), 60);
        const auto scan=b.scan();
        QVERIFY(scan.ok() && !scan.data.isEmpty());
        QVERIFY(a.compare(scan.data).ok());
        QVERIFY(!b.compare(scan.data).ok());
        QVERIFY(!a.compare(scan.data.left(10)).ok());
        QCOMPARE(b.fingerprint().data, number.data);
        QVERIFY(a.establish(b.bundle().data).ok());
        QCOMPARE(b.decrypt(a.encrypt("one").data).data, "one");
        QVERIFY(a.select(x, z).ok() && c.select(z, x).ok());
        QVERIFY(!a.fingerprint().ok());
        QVERIFY(a.trust(c.identity().data).ok() && c.trust(a.identity().data).ok());
        QVERIFY(a.fingerprint().data != number.data);
        QVERIFY(!a.compare(scan.data).ok());
        QVERIFY(a.establish(c.bundle().data).ok());
        QCOMPARE(c.decrypt(a.encrypt("two").data).data, "two");
        CryptoEngine restored(Role::Alice);
        QVERIFY(restored.restore(a.save().data).ok());
        QVERIFY(restored.select(x, y).ok());
        QCOMPARE(restored.fingerprint().data, number.data);
        QCOMPARE(restored.decrypt(b.encrypt("reply").data).data, "reply");
        QVERIFY(!restored.select(z, y).ok());
        QCOMPARE(restored.trust(c.identity().data).error, Error::Identity);
    }
    void maintenance() {
        const auto before=alice->save();
        QVERIFY(before.ok());
        QVERIFY(alice->maintain().ok());
        QCOMPARE(alice->save().data,before.data);
    }
    void reserves() {
        CryptoEngine a(Role::Alice), b(Role::Alice), c(Role::Alice);
        CryptoEngine::Endpoint x{QUuid::createUuid(), 1}, y{QUuid::createUuid(), 2}, z{QUuid::createUuid(), 3};
        QVERIFY(a.select(x, y).ok() && b.select(y, x).ok() && c.select(z, y).ok());
        const auto first = b.issue(), second = b.issue();
        QVERIFY(first.ok() && second.ok() && first.data != second.data);
        QVERIFY(a.trust(b.identity().data).ok() && c.trust(b.identity().data).ok());
        QVERIFY(a.establish(first.data).ok() && c.establish(second.data).ok());
        CryptoEngine restored(Role::Alice);
        QVERIFY(restored.restore(b.save().data).ok());
        QVERIFY(restored.select(y, z).ok() && restored.trust(c.identity().data).ok());
        QCOMPARE(restored.decrypt(c.encrypt("second").data).data, "second");
        QVERIFY(restored.select(y, x).ok() && restored.trust(a.identity().data).ok());
        QCOMPARE(restored.decrypt(a.encrypt("first").data).data, "first");
        QVERIFY(restored.issue().ok());
    }
    void loginProof() {
        QByteArray digest(32, 'x');
        const auto proof = alice->sign(digest);
        QVERIFY(proof.ok());
        QVERIFY(CryptoEngine::verify(alice->identity().data, digest, proof.data));
        QVERIFY(!CryptoEngine::verify(bob->identity().data, digest, proof.data));
        digest[0] = 'y';
        QVERIFY(!CryptoEngine::verify(alice->identity().data, digest, proof.data));
        QVERIFY(!alice->sign("short").ok());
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
    void volume() {
        auto before = alice->save();
        QVERIFY(before.ok());
        for (int i = 0; i < 256; ++i) {
            auto text = QByteArray::number(i) + " 中 English 🙂 with spaces";
            auto cipher = alice->encrypt(text);
            QVERIFY(cipher.ok());
            auto plain = bob->decrypt(cipher.data);
            QVERIFY(plain.ok());
            QCOMPARE(plain.data, text);
        }
        auto after = alice->save();
        QVERIFY(after.ok() && before.data != after.data);
    }
    void lengths() {
        for (int size : {0, 1, 999, 1000, 1024, 8192}) {
            QByteArray text(size, 'x');
            auto cipher = alice->encrypt(text);
            QVERIFY(cipher.ok());
            auto plain = bob->decrypt(cipher.data);
            QVERIFY(plain.ok());
            QCOMPARE(plain.data, text);
        }
    }
    void wrongKey() {
        CryptoEngine other(Role::Bob);
        QVERIFY(other.trust(alice->identity().data).ok());
        auto cipher = alice->encrypt("only Bob");
        QVERIFY(cipher.ok());
        auto rejected = other.decrypt(cipher.data);
        QVERIFY(!rejected.ok() && rejected.data.isEmpty());
        QCOMPARE(bob->decrypt(cipher.data).data, "only Bob");
    }
    void rejectedEncryption() {
        auto before = alice->save();
        QVERIFY(before.ok());
        auto rejected = alice->encrypt(QByteArray(1024 * 1024 + 1, 'x'));
        QCOMPARE(rejected.error, Error::Invalid);
        QVERIFY(rejected.data.isEmpty());
        auto after = alice->save();
        QVERIFY(after.ok() && before.data == after.data);
        QCOMPARE(bob->decrypt(alice->encrypt("still valid").data).data, "still valid");
    }
    void restart() {
        QProcess writer;
        writer.start(QCoreApplication::applicationFilePath(), {"--save"});
        QVERIFY(writer.waitForFinished(15000));
        QCOMPARE(writer.exitStatus(), QProcess::NormalExit);
        QCOMPARE(writer.exitCode(), 0);
        auto bytes = writer.readAllStandardOutput();
        QVERIFY(!bytes.isEmpty());
        QProcess reader;
        reader.start(QCoreApplication::applicationFilePath(), {"--restore"});
        QVERIFY(reader.waitForStarted());
        QCOMPARE(reader.write(bytes), bytes.size());
        reader.closeWriteChannel();
        QVERIFY(reader.waitForFinished(15000));
        QCOMPARE(reader.exitStatus(), QProcess::NormalExit);
        QCOMPARE(reader.exitCode(), 0);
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

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 2 && args[1] == "--save") return checkpoint(true);
    if (args.size() == 2 && args[1] == "--restore") return checkpoint(false);
    Crypto test;
    return QTest::qExec(&test, argc, argv);
}
#include "crypto.moc"
