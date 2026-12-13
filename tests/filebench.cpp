#include "messenger.h"
#include <QTest>
#include <QSignalSpy>
#include <QProcess>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <windows.h>
#include <psapi.h>

QJsonObject resources(DWORD pid) {
    const auto handle=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if (!handle) return {};
    FILETIME start{}, end{}, kernel{}, user{};
    IO_COUNTERS io{};
    PROCESS_MEMORY_COUNTERS memory{};
    QJsonObject row;
    if (GetProcessTimes(handle,&start,&end,&kernel,&user) &&
        GetProcessIoCounters(handle,&io) && GetProcessMemoryInfo(handle,&memory,sizeof(memory))) {
        const auto ticks=[](FILETIME time) { return (quint64(time.dwHighDateTime)<<32)|time.dwLowDateTime; };
        row={{"cpu_ms",qint64((ticks(kernel)+ticks(user))/10000)},
             {"rss_peak",qint64(memory.PeakWorkingSetSize)},{"rss",qint64(memory.WorkingSetSize)},
             {"write_bytes",qint64(io.WriteTransferCount)}};
    }
    CloseHandle(handle);
    return row;
}

class FileBench : public QObject {
    Q_OBJECT
private slots:
    void measure_data() {
        QTest::addColumn<int>("round");
        QTest::newRow("first")<<1;
        QTest::newRow("second")<<2;
    }
    void measure() {
        QFETCH(int,round);
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto cert=folder.filePath("cert");
        QCOMPARE(QProcess::execute(qEnvironmentVariable("CERT_PYTHON"),
            {qEnvironmentVariable("CERT_SCRIPT"),cert}),0);
        QProcess server;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("CIPHERCHAT_SERVER_DATA",folder.path());
        server.setProcessEnvironment(env);
        server.start(qEnvironmentVariable("GROUP_SERVER"),{cert+"/server.pem",cert+"/server.key","0"});
        auto cleanup=qScopeGuard([&]{ server.kill(); server.waitForFinished(); });
        QVERIFY(server.waitForStarted() && server.waitForReadyRead());
        const auto port=QRegularExpression("local port ([0-9]+)").match(QString::fromLatin1(server.readLine())).captured(1).toUShort();
        QVERIFY(port);
        // 回环中继只累计两个方向的 TLS 字节。
        qint64 up=0,down=0;
        QTcpServer relay;
        QVERIFY(relay.listen(QHostAddress::LocalHost));
        connect(&relay,&QTcpServer::newConnection,&relay,[&]{
            auto *a=relay.nextPendingConnection();
            auto *b=new QTcpSocket(a);
            a->setSocketOption(QAbstractSocket::LowDelayOption,1);
            connect(b,&QTcpSocket::connected,b,[b]{b->setSocketOption(QAbstractSocket::LowDelayOption,1);});
            b->connectToHost(QHostAddress::LocalHost,port);
            connect(a,&QTcpSocket::readyRead,b,[&,a,b]{ up+=b->write(a->readAll()); });
            connect(b,&QTcpSocket::readyRead,a,[&,a,b]{ down+=a->write(b->readAll()); });
        });
        Messenger a(folder.filePath("alice"),true), b(folder.filePath("bob"),true);
        QSignalSpy first(&a,&Messenger::online), second(&b,&Messenger::online);
        const auto login=[&](Messenger &user,QString name) {
            user.loginAccount("127.0.0.1",relay.serverPort(),cert+"/ca.pem",name,name,"synthetic-benchmark-123",true);
        };
        login(a,"alice");
        QTRY_COMPARE(first.size(),1);
        login(b,"bob");
        QTRY_COMPARE(second.size(),1);
        bool invited=false;
        connect(&b,&Messenger::accountEvent,this,[&](QString,QJsonObject data){
            if (!data.value("requests").toArray().isEmpty()) invited=true;
        });
        a.accountAction("contact",{{"to",b.address()},{"action","request"}});
        QTRY_VERIFY(invited);
        b.accountAction("contact",{{"to",a.address()},{"action","accept"}});
        QTRY_VERIFY(a.accept(b.address()));
        QTRY_VERIFY(b.accept(a.address()));
        const auto number=a.number(b.address());
        QCOMPARE(number,b.number(a.address()));
        QVERIFY(a.verify(b.address(),number) && b.verify(a.address(),number));
        QFile file(folder.filePath("fixture.dat"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray block(1048576,'A');
        for (int i=0;i<100;++i) QCOMPARE(file.write(block),block.size());
        file.close();
        QSignalSpy saved(&b,&Messenger::fileComplete);
        QString message;
        QEventLoop loop;
        QTimer deadline;
        deadline.setSingleShot(true);
        connect(&deadline,&QTimer::timeout,&loop,&QEventLoop::quit);
        connect(&b,&Messenger::fileComplete,&loop,&QEventLoop::quit);
        QElapsedTimer clock;
        qint64 start=-1,chat=-1;
        connect(&a,&Messenger::fileProgress,this,[&](QString stage,qint64 bytes,qint64){
            if (stage=="upload" && bytes>0 && start<0) {
                start=clock.elapsed();
                a.send(b.address(),"in flight");
            }
        });
        connect(&b,&Messenger::receivedMessage,this,[&](QString,QString id,QString body,QString){
            if (body=="in flight") chat=clock.elapsed()-start;
            else { message=id; loop.quit(); }
        });
        {
            message.clear();
            saved.clear();
            start=chat=-1;
            up=down=0;
            const auto client=resources(GetCurrentProcessId()),host=resources(DWORD(server.processId()));
            clock.start();
            QVERIFY(a.sendFile(b.address(),false,file.fileName()));
            deadline.start(140000);
            if (message.isEmpty()) loop.exec();
            QVERIFY(!message.isEmpty());
            QVERIFY(chat>=0 && start>=0);
            const auto upload=clock.restart();
            QFile copy(folder.filePath(QString::number(round)+".out"));
            QVERIFY(b.saveFile(a.address(),false,message,copy.fileName()));
            deadline.start(140000);
            if (saved.isEmpty()) loop.exec();
            QCOMPARE(saved.size(),1);
            QCOMPARE(saved.first().first().toString(),"authenticated");
            const auto download=clock.elapsed();
            const QJsonObject result{{"round",round},{"upload_ms",upload},{"download_ms",download},{"chat_ms",chat},
                {"client_before",client},{"client_after",resources(GetCurrentProcessId())},
                {"server_before",host},{"server_after",resources(DWORD(server.processId()))},
                {"tls_up",up},{"tls_down",down}};
            QVERIFY(up>file.size() && down>file.size());
            QVERIFY(!client.isEmpty() && !host.isEmpty());
            QVERIFY(copy.open(QIODevice::ReadOnly));
            for (int i=0;i<100;++i) QVERIFY(copy.read(block.size())==block);
            QVERIFY(copy.atEnd());
            qInfo().noquote()<<QJsonDocument(result).toJson(QJsonDocument::Compact);
        }
    }
};
QTEST_GUILESS_MAIN(FileBench)
#include "filebench.moc"
