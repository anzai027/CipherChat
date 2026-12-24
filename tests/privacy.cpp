#include "privacy.h"
#include "guard.h"
#include <QImage>
#include <QBuffer>
#include <QtTest>

class PrivacyTest : public QObject {
    Q_OBJECT
private slots:
    void idle() {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        Guard guard(folder.filePath("lock"));
        const auto password=QUuid::createUuid().toString();
        QVERIFY(guard.configure({},password,1,false));
        QSignalSpy events(&guard,&Guard::switched);
        QTimer background;
        int ticks=0;
        connect(&background,&QTimer::timeout,&guard,[&]{++ticks;});
        QElapsedTimer clock;
        clock.start();
        background.start(250);
        QVERIFY(events.wait(65000));
        QVERIFY(guard.locked());
        QVERIFY(clock.elapsed()>=59900 && ticks>100);
        qInfo()<<"idle_ms"<<clock.elapsed()<<"background_ticks"<<ticks;
        QVERIFY(guard.unlock(password));
        QVERIFY(!guard.locked());
    }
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
    void orientation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage art(160,80,QImage::Format_RGB32);
        art.fill(Qt::green);
        for (int y=0;y<80;++y)
            for (int x=0;x<80;++x) art.setPixelColor(x,y,Qt::blue);
        QBuffer data;
        QVERIFY(data.open(QIODevice::WriteOnly));
        QVERIFY(art.save(&data,"JPEG"));
        // 模拟手机在照片里标记顺时针旋转九十度。
        auto jpeg=data.data();
        jpeg.insert(2,QByteArray::fromHex("ffe1002245786966000049492a0008000000010012010300010000000600000000000000"));
        QFile file(dir.filePath("photo.jpg"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(jpeg),jpeg.size());
        file.close();
        const auto png=Privacy::preview(file.fileName(),"image/jpeg","photo.jpg");
        const auto result=QImage::fromData(png,"PNG");
        QCOMPARE(result.size(),QSize(78,156));
        QVERIFY(result.pixelColor(30,30).blue()>220);
        QVERIFY(result.pixelColor(30,120).green()>220);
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
