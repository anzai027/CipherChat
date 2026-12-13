#include "privacy.h"
#include <QImage>
#include <QtTest>

class PrivacyTest : public QObject {
    Q_OBJECT
private slots:
    void qr() {
        QTemporaryDir dir;
        QFile file(dir.filePath("code.png"));
        const QByteArray bytes(65,'A');
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write(Privacy::code(bytes))>0);
        file.close();
        QCOMPARE(Privacy::decode(file.fileName()),bytes);
        QVERIFY(file.resize(30));
        QVERIFY(Privacy::decode(file.fileName()).isEmpty());
        QVERIFY(Privacy::code(QByteArray(129,'a')).isEmpty());
    }
    void delivery() {
        QTemporaryDir dir;
        QFile source(dir.filePath("verified")), output(dir.filePath("export"));
        QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("synthetic"),9);
        source.close();
        QVERIFY(!Privacy::deliver(source.fileName(),output.fileName(),true));
        QVERIFY(!output.exists());
        QVERIFY(output.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        output.close();
        QVERIFY(!Privacy::deliver(source.fileName(),output.fileName(),false));
        QCOMPARE(output.size(),0);
        QVERIFY(output.remove());
        QVERIFY(Privacy::deliver(source.fileName(),output.fileName(),false));
        QVERIFY(!source.exists());
        QVERIFY(output.open(QIODevice::ReadOnly));
        QCOMPARE(output.readAll(),"synthetic");
    }
    void images() {
        QTemporaryDir dir;
        QFile file(dir.filePath("image"));
        const auto png=[&]{return Privacy::preview(file.fileName(),"image/png","test.png");};
        for (auto size:{QSize(100,100),QSize(4097,1),QSize(2049,2048)}) {
            QImage image(size,QImage::Format_RGB32);
            image.fill(Qt::blue);
            QVERIFY(image.save(file.fileName(),"PNG"));
            QCOMPARE(png().isEmpty(),size.width()!=100);
            QVERIFY(Privacy::preview(file.fileName(),"image/png","test.jpg").isEmpty());
            QVERIFY(Privacy::preview(file.fileName(),"image/gif","test.gif").isEmpty());
            QVERIFY(file.resize(file.size()-3));
            QVERIFY(png().isEmpty());
        }
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not-a-real-image");
        file.close();
        QVERIFY(png().isEmpty());
        QVERIFY(file.resize(8388609));
        QVERIFY(png().isEmpty());
    }
};
QTEST_GUILESS_MAIN(PrivacyTest)
#include "privacy.moc"
