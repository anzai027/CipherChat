#include "engine.h"
#include "vault.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class Storage : public QObject {
    Q_OBJECT
private slots:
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
