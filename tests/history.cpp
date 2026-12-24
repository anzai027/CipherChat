#include "history.h"
#include "messenger.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class HistoryTest : public QObject {
    Q_OBJECT
private slots:
    void journalReplay() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path=folder.filePath("alice");
        const auto id=QUuid::createUuid();
        QString account;
        QByteArray cipher;
        {
            Device alice(path), bob(folder.filePath("bob"));
            const auto peer=bob.address();
            account=peer.account.toString(QUuid::WithoutBraces);
            QVERIFY(alice.trust(peer,bob.identity().data).ok());
            QVERIFY(bob.trust(alice.address(),alice.identity().data).ok());
            QVERIFY(alice.establish(peer,bob.issue().data).ok());
            cipher=alice.seal(peer,id,"journal replay marker",true).data;
            QVERIFY(!cipher.isEmpty());
            History history(path+".history.sqlite",alice.address().account);
            QVERIFY(history.ready());
            QVERIFY(history.put(account,id.toString(QUuid::WithoutBraces),true,"journal replay marker"));
            const auto journal=alice.archived();
            QCOMPARE(journal.size(),1);
            alice.forget(journal.keys().first());
            QVERIFY(alice.archived().isEmpty());
        }
        {
            Device alice(path);
            QCOMPARE(alice.archived().size(),1);
            QVERIFY(!alice.pending().isEmpty());
        }
        {
            Messenger alice(path,true);
            QCOMPARE(alice.historyPage(account,0).value("rows").toList().size(),1);
            QVERIFY(alice.historyClear(account));
        }
        Messenger alice(path,true);
        const auto page=alice.historyPage(account,0);
        QVERIFY(!page.contains("error"));
        QVERIFY(page.value("rows").toList().isEmpty());
        QCOMPARE(QByteArray::fromBase64(alice.pendingMessages().begin().value().toObject()
                                      .value("cipher").toString().toLatin1()),cipher);
    }

    void previewStatus() {
        QTemporaryDir folder;
        const auto owner=QUuid::createUuid();
        const auto peer=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        History history(folder.filePath("preview.sqlite"),owner);
        QVERIFY(history.ready());
        QVERIFY(history.put(peer,id,true,"receipt"));
        for (int progress:{1,2,3}) {
            QVERIFY(history.status(peer,id,progress));
            const auto last=history.summary().value(peer).toMap();
            QCOMPARE(last.value("message").toString(),id);
            QCOMPARE(last.value("progress").toInt(),progress);
        }
        QVERIFY(history.put(peer,QUuid::createUuid().toString(QUuid::WithoutBraces),false,"reply"));
        QVERIFY(!history.summary().value(peer).toMap().contains("mark"));
        QVERIFY(!history.summary().value(peer).toMap().contains("progress"));
    }

    void persistence() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path=folder.filePath("history.sqlite");
        const auto owner=QUuid::createUuid();
        const auto peer=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto other=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString text="保密记录 history-only-marker";
        {
            History history(path,owner);
            QVERIFY(history.ready());
            QVERIFY(history.put(peer,id,false,text));
            QVERIFY(history.put(peer,id,false,text));
            QVERIFY(history.settings(peer,true,true));
            QVERIFY(history.cache(QJsonArray{QJsonObject{{"account",peer},{"name","测试联系人"},{"key","unused"}}}));
            QCOMPARE(history.summary().value(peer).toMap().value("unread").toInt(),1);
            for (int i=0;i<140;++i)
                QVERIFY(history.put(peer,QUuid::createUuid().toString(QUuid::WithoutBraces),true,QString::number(i)));
        }
        {
            History history(path,owner);
            QVERIFY(history.ready());
            QCOMPARE(history.contacts().first().toObject().value("name").toString(),"测试联系人");
            QVERIFY(!history.contacts().first().toObject().contains("key"));
            auto page=history.page(peer,0);
            QCOMPARE(page.value("rows").toList().size(),60);
            QVERIFY(page.value("next").toLongLong()>0);
            page=history.page(peer,page.value("next").toLongLong());
            QCOMPARE(page.value("rows").toList().size(),60);
            QCOMPARE(history.page(other,0).value("rows").toList().size(),0);
            auto search=history.page(peer,0,"history-only-marker");
            QCOMPARE(search.value("rows").toList().size(),0);
            search=history.page(peer,search.value("next").toLongLong(),"history-only-marker");
            QCOMPARE(search.value("rows").toList().first().toMap().value("body").toString(),text);
            QCOMPARE(history.summary().value(peer).toMap().value("preview").toString(),"139");
            QVERIFY(history.summary().value(peer).toMap().value("pinned").toBool());
            QVERIFY(history.summary().value(peer).toMap().value("muted").toBool());
            QVERIFY(history.seen(peer));
            QCOMPARE(history.summary().value(peer).toMap().value("unread").toInt(),0);
        }
        QProcess second;
        second.start(QCoreApplication::applicationFilePath(),{"--read",path,owner.toString(),peer});
        QVERIFY(second.waitForFinished(10000));
        QCOMPARE(second.exitStatus(),QProcess::NormalExit);
        QCOMPARE(second.exitCode(),0);
        QFile raw(path);
        QVERIFY(raw.open(QIODevice::ReadOnly));
        const auto bytes=raw.readAll();
        QVERIFY(!bytes.contains("history-only-marker") && !bytes.contains(text.toUtf8()));
        raw.close();
        {
            History mismatch(path,QUuid::createUuid());
            QVERIFY(!mismatch.ready());
            QVERIFY(mismatch.page(peer,0).value("error").toBool());
        }
        {
            History history(path,owner);
            QVERIFY(history.ready());
            QVERIFY(history.clear(peer));
            QVERIFY(history.page(peer,0).value("rows").toList().isEmpty());
        }
        {
            Vault key(path+".key");
            QCOMPARE(key.save(QByteArray(32,'a')),Vault::Status::Ok);
        }
        History wrongKey(path,owner);
        QVERIFY(!wrongKey.ready());
    }
};
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.size()==5 && args[1]=="--read") {
        History history(args[2],QUuid(args[3]));
        if (!history.ready()) return 1;
        const auto first=history.page(args[4],0,"history-only-marker");
        const auto rows=history.page(args[4],first.value("next").toLongLong(),"history-only-marker").value("rows").toList();
        return rows.size()==1 && rows.first().toMap().value("body").toString()=="保密记录 history-only-marker" ? 0 : 2;
    }
    HistoryTest tests;
    return QTest::qExec(&tests,argc,argv);
}
#include "history.moc"
