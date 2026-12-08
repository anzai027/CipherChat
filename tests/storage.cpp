#include "device.h"
#include "vault.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class Storage : public QObject {
    Q_OBJECT
private slots:
    void delivery() {
        QTemporaryDir dir;
        Device bob(dir.filePath("bob")), carol(dir.filePath("carol"));
        QVERIFY(bob.ready() && carol.ready());
        const auto path = dir.filePath("alice");
        const auto id = QUuid::createUuid();
        CryptoEngine::Endpoint alice;
        QByteArray bytes, key;
        {
            Device sender(path);
            QVERIFY(sender.ready());
            alice = sender.address();
            key = sender.identity().data;
            QVERIFY(sender.trust(bob.address(), bob.identity().data).ok());
            QVERIFY(bob.trust(alice, key).ok());
            QVERIFY(sender.establish(bob.address(), bob.issue().data).ok());
            auto sealed = sender.seal(bob.address(), id, "private content");
            QVERIFY(sealed.ok());
            bytes = sealed.data;
            QVERIFY(!bytes.contains("private content"));
        }
        Device sender(path);
        QVERIFY(sender.ready());
        QCOMPARE(sender.identity().data, key);
        QCOMPARE(sender.retry(bob.address(), id), bytes);
        QVERIFY(sender.retry(carol.address(), id).isEmpty());
        QVERIFY(!bob.open(alice, QUuid::createUuid(), bytes).ok());
        QVERIFY(!carol.open(alice, id, bytes).ok());
        QCOMPARE(bob.open(alice, id, bytes).data, "private content");
        QCOMPARE(bob.open(alice, id, bytes).error, CryptoEngine::Error::Duplicate);
        auto reply = QUuid::createUuid();
        QCOMPARE(sender.open(bob.address(), reply, bob.seal(alice, reply, "ok").data).data, "ok");
        QVERIFY(sender.acknowledge(id));
        QVERIFY(sender.retry(bob.address(), id).isEmpty());
        QVERIFY(QFile::rename(path, path + ".previous"));
        QVERIFY(QDir().mkdir(path));
        auto blocked = sender.seal(bob.address(), QUuid::createUuid(), "blocked");
        QVERIFY(!blocked.ok() && blocked.data.isEmpty());
        QVERIFY(!sender.ready());
    }
    void restart() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("device");
        QByteArray id, state;
        {
            CryptoEngine engine(CryptoEngine::Role::Alice);
            id = engine.identity().data;
            QVERIFY(!id.isEmpty());
            auto snapshot = engine.save();
            QVERIFY(snapshot.ok());
            Vault vault(path);
            QCOMPARE(vault.load(state), Vault::Status::Missing);
            QCOMPARE(vault.save(snapshot.data), Vault::Status::Ok);
            Vault other(path);
            QCOMPARE(other.save(snapshot.data), Vault::Status::Locked);
            QFile disk(path);
            QVERIFY(disk.open(QIODevice::ReadOnly));
            QVERIFY(!disk.readAll().contains(snapshot.data));
        }
        Vault vault(path);
        QCOMPARE(vault.load(state), Vault::Status::Ok);
        CryptoEngine engine(CryptoEngine::Role::Alice);
        QVERIFY(engine.restore(state).ok());
        QCOMPARE(engine.identity().data, id);
        QFile disk(path);
        QVERIFY(disk.open(QIODevice::ReadWrite));
        QVERIFY(disk.resize(8));
        disk.close();
        QCOMPARE(vault.load(state), Vault::Status::Invalid);
        QVERIFY(state.isEmpty());
    }
};
QTEST_GUILESS_MAIN(Storage)
#include "storage.moc"
