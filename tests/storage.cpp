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
    void crash_data() {
        QTest::addColumn<bool>("received");
        QTest::newRow("sender committed before transmitting") << false;
        QTest::newRow("recipient committed before sending the receipt") << true;
    }
    void crash() {
        QFETCH(bool, received);
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(),
                    {received ? "--interrupt-receipt" : "--interrupt",folder.path()});
        QVERIFY(child.waitForFinished(30000));
        QCOMPARE(child.exitCode(),73);
        Device sender(folder.filePath("sender")), recipient(folder.filePath("recipient"));
        QVERIFY(sender.ready() && recipient.ready());
        const auto queue=sender.pending();
        QCOMPARE(queue.size(),1);
        const QUuid id(queue.keys().first());
        const auto cipher=sender.retry(recipient.address(),id);
        Device::Receipt receipt;
        const auto opened=recipient.open(sender.address(),id,cipher,&receipt,true);
        if (received) {
            QCOMPARE(opened.error,CryptoEngine::Error::Duplicate);
            QVERIFY(opened.data.isEmpty());
        } else {
            QCOMPARE(opened.data,"interrupted");
        }
        QCOMPARE(recipient.archived().size(),1);
        QVERIFY(!receipt.cipher.isEmpty());
        Device::Receipt again;
        QCOMPARE(recipient.open(sender.address(),id,cipher,&again,true).error,CryptoEngine::Error::Duplicate);
        QCOMPARE(again.id,receipt.id);
        QCOMPARE(again.cipher,receipt.cipher);
        QCOMPARE(recipient.archived().size(),1);
        Device::Receipt delivered;
        QVERIFY(sender.open(recipient.address(),again.id,again.cipher,&delivered).ok());
        QVERIFY(delivered.delivered && delivered.original==id);
        QVERIFY(sender.pending().isEmpty());
    }
    void receiveBeforeCommit() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path=folder.filePath("bob"), previous=path+".original";
        Device alice(folder.filePath("alice"));
        const auto id=QUuid::createUuid();
        QByteArray cipher;
        {
            Device bob(path);
            QVERIFY(alice.trust(bob.address(),bob.identity().data).ok());
            QVERIFY(bob.trust(alice.address(),alice.identity().data).ok());
            QVERIFY(alice.establish(bob.address(),bob.issue().data).ok());
            cipher=alice.seal(bob.address(),id,"recover after receive write failure").data;
            QVERIFY(!cipher.isEmpty());
            QVERIFY(QFile::rename(path,previous));
            QVERIFY(QDir().mkdir(path));
            Device::Receipt blocked;
            auto result=bob.open(alice.address(),id,cipher,&blocked,true);
            QVERIFY(!result.ok() && result.data.isEmpty());
            QVERIFY(blocked.cipher.isEmpty());
            QVERIFY(!bob.ready());
        }
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(previous,path));
        Device::Receipt saved;
        {
            Device bob(path);
            QVERIFY(bob.ready());
            QCOMPARE(bob.open(alice.address(),id,cipher,&saved,true).data,"recover after receive write failure");
            QVERIFY(!saved.cipher.isEmpty());
        }
        Device bob(path);
        Device::Receipt replay;
        QCOMPARE(bob.open(alice.address(),id,cipher,&replay,true).error,CryptoEngine::Error::Duplicate);
        QCOMPARE(replay.id,saved.id);
        QCOMPARE(replay.cipher,saved.cipher);
        QCOMPARE(bob.archived().size(),1);
        Device::Receipt receipt;
        QVERIFY(alice.open(bob.address(),replay.id,replay.cipher,&receipt).ok());
        QVERIFY(receipt.delivered && receipt.original==id);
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
    if (args.size()==3 && (args[1]=="--interrupt" || args[1]=="--interrupt-receipt")) {
        QDir path(args[2]);
        Device a(path.filePath("sender")), b(path.filePath("recipient"));
        if (!a.trust(b.address(),b.identity().data).ok() || !b.trust(a.address(),a.identity().data).ok() ||
            !a.establish(b.address(),b.issue().data).ok()) return 1;
        const auto id=QUuid::createUuid();
        const auto cipher=a.seal(b.address(),id,"interrupted");
        if (!cipher.ok()) return 1;
        if (args[1]=="--interrupt-receipt") {
            Device::Receipt receipt;
            if (!b.open(a.address(),id,cipher.data,&receipt,true).ok() || receipt.cipher.isEmpty()) return 1;
        }
        std::_Exit(73);
    }
    Storage test;
    return QTest::qExec(&test,argc,argv);
}
#include "storage.moc"
