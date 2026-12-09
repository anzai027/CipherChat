#include "device.h"
#include "vault.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <cstdlib>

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
        Device::Receipt receipt;
        QCOMPARE(bob.open(alice, id, bytes, &receipt).data, "private content");
        QCOMPARE(bob.open(alice, id, bytes).error, CryptoEngine::Error::Duplicate);
        auto reply = QUuid::createUuid();
        QCOMPARE(sender.open(bob.address(), reply, bob.seal(alice, reply, "ok").data).data, "ok");
        Device::Receipt confirmed;
        QVERIFY(sender.open(bob.address(),receipt.id,receipt.cipher,&confirmed).ok());
        QVERIFY(confirmed.delivered && confirmed.original==id);
        QVERIFY(sender.retry(bob.address(), id).isEmpty());
        QVERIFY(QFile::rename(path, path + ".previous"));
        QVERIFY(QDir().mkdir(path));
        auto blocked = sender.seal(bob.address(), QUuid::createUuid(), "blocked");
        QVERIFY(!blocked.ok() && blocked.data.isEmpty());
        QVERIFY(!sender.ready());
    }
    void crash() {
        QTemporaryDir folder;
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(),{"--interrupt",folder.path()});
        QVERIFY(child.waitForFinished(30000));
        QCOMPARE(child.exitCode(),73);
        Device sender(folder.filePath("sender")), recipient(folder.filePath("recipient"));
        QVERIFY(sender.ready() && recipient.ready());
        const auto queue=sender.pending();
        QCOMPARE(queue.size(),1);
        const QUuid id(queue.keys().first());
        const auto cipher=sender.retry(recipient.address(),id);
        Device::Receipt receipt;
        QCOMPARE(recipient.open(sender.address(),id,cipher,&receipt).data,"interrupted");
        QVERIFY(!receipt.cipher.isEmpty());
        Device::Receipt again;
        QCOMPARE(recipient.open(sender.address(),id,cipher,&again).error,CryptoEngine::Error::Duplicate);
        QCOMPARE(again.cipher,receipt.cipher);
        Device::Receipt delivered;
        QVERIFY(sender.open(recipient.address(),again.id,again.cipher,&delivered).ok());
        QVERIFY(delivered.delivered && delivered.original==id);
        QVERIFY(sender.pending().isEmpty());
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
            CryptoEngine bob(CryptoEngine::Role::Bob);
            QVERIFY(engine.trust(bob.identity().data).ok());
            QVERIFY(engine.establish(bob.bundle().data).ok());
            auto snapshot = engine.save();
            QVERIFY(snapshot.ok());
            Vault vault(path);
            QCOMPARE(vault.load(state), Vault::Status::Missing);
            QCOMPARE(vault.save(snapshot.data), Vault::Status::Ok);
            Vault other(path);
            QCOMPARE(other.save(snapshot.data), Vault::Status::Locked);
            QFile disk(path);
            QVERIFY(disk.open(QIODevice::ReadOnly));
            const auto protectedBytes=disk.readAll();
            QVERIFY(!protectedBytes.contains(snapshot.data));
            const auto record=QJsonDocument::fromJson(snapshot.data).object();
            for (const auto &field : {"identity","single","signed","kyber","session"}) {
                const auto array=record.value(field).toArray();
                QVERIFY(!array.isEmpty());
                QByteArray raw;
                for (const auto &v : array) raw.append(char(v.toInt()));
                QVERIFY(!protectedBytes.contains(raw));
                QVERIFY(!protectedBytes.contains(QJsonDocument(array).toJson(QJsonDocument::Compact)));
            }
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
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    auto args=app.arguments();
    if (args.size()==3 && args[1]=="--interrupt") {
        QDir path(args[2]);
        Device a(path.filePath("sender")), b(path.filePath("recipient"));
        if (!a.trust(b.address(),b.identity().data).ok() || !b.trust(a.address(),a.identity().data).ok() ||
            !a.establish(b.address(),b.issue().data).ok() ||
            !a.seal(b.address(),QUuid::createUuid(),"interrupted").ok()) return 1;
        std::_Exit(73);
    }
    Storage test;
    return QTest::qExec(&test,argc,argv);
}
#include "storage.moc"
