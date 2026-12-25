#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QtTest>

class Startup : public QObject
{
    Q_OBJECT

private slots:
    void loadsWindow_data()
    {
        QTest::addColumn<QStringList>("args");
        QTest::newRow("standard") << QStringList{};
        QTest::newRow("reduced") << QStringList{"--reduce-motion"};
        QTest::newRow("local") << QStringList{"--local"};
        QTest::newRow("local-reduced") << QStringList{"--local","--reduce-motion"};
        QTest::newRow("reduced-local") << QStringList{"--reduce-motion","--local"};
    }

    void loadsWindow()
    {
        const auto path = qEnvironmentVariable("CIPHERCHAT_EXE");
        QVERIFY2(!path.isEmpty(), "Run this test through CTest to set CIPHERCHAT_EXE.");

        QFETCH(QStringList, args);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QProcess app;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
        env.insert(QStringLiteral("CIPHERCHAT_PROFILE"), dir.path());
        env.remove(QStringLiteral("CIPHERCHAT_LOCAL_CA"));
        app.setProcessEnvironment(env);
        app.setProcessChannelMode(QProcess::MergedChannels);
        app.start(path, args << QStringLiteral("--smoke-test"));

        QVERIFY2(app.waitForStarted(5000), qPrintable(app.errorString()));
        if (!app.waitForFinished(20000)) {
            app.kill();
            app.waitForFinished(2000);
            QFAIL("CipherChat did not exit within 20 seconds.");
        }

        QVERIFY2(app.exitStatus() == QProcess::NormalExit && app.exitCode() == 0,
                 qPrintable(QStringLiteral("Exit code %1. %2")
                                .arg(app.exitCode())
                                .arg(QString::fromLocal8Bit(app.readAll()))));
        QCOMPARE(QDir(dir.path()).exists("local"),args.contains("--local"));
        if (args.contains("--local")) QVERIFY(!QDir(dir.path()).exists("azure"));
    }
};

QTEST_GUILESS_MAIN(Startup)
#include "startup.moc"
