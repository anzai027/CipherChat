#include <QProcess>
#include <QProcessEnvironment>
#include <QtTest>

class Startup : public QObject
{
    Q_OBJECT

private slots:
    void loadsWindow()
    {
        const auto path = qEnvironmentVariable("CIPHERCHAT_EXE");
        QVERIFY2(!path.isEmpty(), "Run this test through CTest to set CIPHERCHAT_EXE.");

        QProcess app;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
        app.setProcessEnvironment(env);
        app.setProcessChannelMode(QProcess::MergedChannels);
        app.start(path, {QStringLiteral("--smoke-test")});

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
