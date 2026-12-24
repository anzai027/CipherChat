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
        QTest::addColumn<bool>("reduced");
        QTest::newRow("standard") << false;
        QTest::newRow("reduced") << true;
    }

    void loadsWindow()
    {
        const auto path = qEnvironmentVariable("CIPHERCHAT_EXE");
        QVERIFY2(!path.isEmpty(), "Run this test through CTest to set CIPHERCHAT_EXE.");

        QFETCH(bool, reduced);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QProcess app;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
        env.insert(QStringLiteral("CIPHERCHAT_PROFILE"), dir.path());
        app.setProcessEnvironment(env);
        app.setProcessChannelMode(QProcess::MergedChannels);
        QStringList args;
        if (reduced) args << QStringLiteral("--reduce-motion");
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
    }
};

QTEST_GUILESS_MAIN(Startup)
#include "startup.moc"
