#include "attachment.h"

#include <QFile>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <sodium.h>

using namespace Attachment;

namespace {
Description describe(qint64 size) {
    return {QUuid::createUuid(),QUuid::createUuid(),size,QStringLiteral("课程资料 ①.txt"),"text/plain"};
}

bool put(const QString &path,const QByteArray &bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.flush();
}

QByteArray get(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool same(const QString &one,const QString &two) {
    QFile a(one),b(two);
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly) || a.size()!=b.size()) return false;
    while (!a.atEnd()) {
        const auto block=a.read(chunk);
        if (block.isEmpty() || block!=b.read(chunk)) return false;
    }
    return b.atEnd();
}

template<class T> void append(QByteArray &bytes,T value) {
    char frame[sizeof(T)];
    qToBigEndian(value,frame);
    bytes.append(frame,sizeof(frame));
}
}

class AttachmentsTest final : public QObject {
    Q_OBJECT
private slots:
    void roundtrip_data();
    void roundtrip();
    void reject_data();
    void reject();
    void names_data();
    void names();
    void cancelled();
    void storage();
    void outputFailure() {
        QTemporaryDir dir;
        QFile input(dir.filePath("input")), cipher(dir.filePath("cipher"));
        QVERIFY(put(input.fileName(),"synthetic"));
        QVERIFY(input.open(QIODevice::ReadOnly));
        auto description=describe(9);
        Key key;
        QCOMPARE(Codec::seal(input,cipher.fileName(),description,key),Error::Ok);
        QVERIFY(cipher.open(QIODevice::ReadOnly));
        const auto path=dir.filePath("missing/plain");
        QCOMPARE(Codec::open(cipher,path,description,key),Error::Write);
        QVERIFY(!QFile::exists(path));
    }
    void freshKeys();
};

void AttachmentsTest::roundtrip_data() {
    QTest::addColumn<qint64>("size");
    for (const auto size : {qint64(0),qint64(1024),chunk-1,chunk,chunk+1,16*chunk,160*chunk,800*chunk,limit})
        QTest::newRow(qPrintable(QString::number(size))) << size;
}

void AttachmentsTest::roundtrip() {
    QFETCH(qint64,size);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile source(dir.filePath("source")), cipher(dir.filePath("cipher"));
    const auto output=dir.filePath("output");
    QByteArray block(chunk,Qt::Uninitialized);
    for (qsizetype i=0;i<block.size();++i) block[i]=char(i%251);
    QVERIFY(source.open(QIODevice::WriteOnly));
    for (qint64 pos=0;pos<size;pos+=chunk)
        QCOMPARE(source.write(block.constData(),qMin(chunk,size-pos)),qMin(chunk,size-pos));
    source.close();
    QVERIFY(source.open(QIODevice::ReadOnly));
    Key key;
    const auto description=describe(size);
    QElapsedTimer clock;
    clock.start();
    QCOMPARE(Codec::seal(source,cipher.fileName(),description,key),Error::Ok);
    const auto seal=clock.nsecsElapsed();
    QCOMPARE(cipher.size(),Codec::sealedSize(size));
    QVERIFY(cipher.open(QIODevice::ReadOnly));
    Key other;
    QVERIFY(other.import(key.view()));
    clock.restart();
    QCOMPARE(Codec::open(cipher,output,description,other),Error::Ok);
    const auto open=clock.nsecsElapsed();
    QVERIFY(same(source.fileName(),output));
    qInfo()<<"attachment-format bytes"<<size<<"cipher"<<cipher.size()<<"seal-ns"<<seal<<"open-ns"<<open;
}

void AttachmentsTest::reject_data() {
    QTest::addColumn<QString>("mutation");
    for (const auto name : {"magic","header","payload","last-byte","truncate","suffix","length","swap","repeat",
                            "key","attachment","blob","name","media","size","valid-nonfinal"})
        QTest::newRow(name) << QString::fromLatin1(name);
}

void AttachmentsTest::reject() {
    QFETCH(QString,mutation);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile source(dir.filePath("source")), cipher(dir.filePath("cipher"));
    const auto output=dir.filePath("output");
    auto description=describe(2*chunk+23);
    QVERIFY(put(source.fileName(),QByteArray(description.size,'z')));
    QVERIFY(source.open(QIODevice::ReadOnly));
    Key key;
    QCOMPARE(Codec::seal(source,cipher.fileName(),description,key),Error::Ok);
    auto bytes=get(cipher.fileName());
    constexpr auto start=4+crypto_secretstream_xchacha20poly1305_HEADERBYTES;
    constexpr auto frame=4+chunk+crypto_secretstream_xchacha20poly1305_ABYTES;
    if (mutation=="magic") bytes[0]='x';
    if (mutation=="header") bytes[7]^=1;
    if (mutation=="payload") bytes[start+8]^=1;
    if (mutation=="last-byte") bytes[bytes.size()-1]^=1;
    if (mutation=="truncate") bytes.chop(1);
    if (mutation=="suffix") bytes+='x';
    if (mutation=="length") bytes[start]='\x7f';
    if (mutation=="swap") bytes.replace(start,2*frame,bytes.mid(start+frame,frame)+bytes.mid(start,frame));
    if (mutation=="repeat") bytes.replace(start+frame,frame,bytes.mid(start,frame));
    if (mutation=="attachment") description.attachment=QUuid::createUuid();
    if (mutation=="blob") description.blob=QUuid::createUuid();
    if (mutation=="name") description.name="other.txt";
    if (mutation=="media") description.media="text/html";
    if (mutation=="size") --description.size;
    if (mutation=="key") QVERIFY(key.import(QByteArray(32,'x')));
    if (mutation=="valid-nonfinal") {
        description.size=1;
        crypto_secretstream_xchacha20poly1305_state state{};
        QByteArray ad("CCA1");
        ad+=description.attachment.toRfc4122()+description.blob.toRfc4122();
        append(ad,quint64(1));
        for (const auto &field : {description.name.toUtf8(),description.media.toUtf8()}) {
            append(ad,quint16(field.size()));
            ad+=field;
        }
        bytes=QByteArray("CCA1");
        bytes.resize(start);
        const auto raw=reinterpret_cast<const unsigned char *>(key.view().data());
        QCOMPARE(crypto_secretstream_xchacha20poly1305_init_push(&state,
                 reinterpret_cast<unsigned char *>(bytes.data()+4),raw),0);
        unsigned char data[1+crypto_secretstream_xchacha20poly1305_ABYTES], message='x';
        unsigned long long length=0;
        QCOMPARE(crypto_secretstream_xchacha20poly1305_push(&state,data,&length,&message,1,
                 reinterpret_cast<const unsigned char *>(ad.constData()),ad.size(),
                 crypto_secretstream_xchacha20poly1305_TAG_MESSAGE),0);
        append(bytes,quint32(length));
        bytes.append(reinterpret_cast<const char *>(data),length);
        sodium_memzero(&state,sizeof(state));
    }
    QVERIFY(put(cipher.fileName(),bytes));
    QVERIFY(put(output,"previous"));
    QVERIFY(cipher.open(QIODevice::ReadOnly));
    QVERIFY(Codec::open(cipher,output,description,key)!=Error::Ok);
    QCOMPARE(get(output),QByteArray("previous"));
}

void AttachmentsTest::names_data() {
    QTest::addColumn<QString>("name");
    int number=0;
    for (const auto name : {"../notes.txt","x\\y.txt","C:notes.txt","NUL.txt","COM1","LPT9.log",
                            "notes. ","dir/notes.txt","file?.txt",".","..","a\nb.txt"})
        QTest::newRow(qPrintable(QString("invalid-%1").arg(++number))) << QString::fromLatin1(name);
    QTest::newRow("unicode-device") << QStringLiteral("COM¹.txt");
    QTest::newRow("bidi") << QStringLiteral("data\u202Etxt");
}

void AttachmentsTest::names() {
    QFETCH(QString,name);
    auto description=describe(0);
    QVERIFY(description.valid());
    description.name=name;
    QVERIFY(!description.valid());
}

void AttachmentsTest::cancelled() {
    QTemporaryDir dir;
    QFile source(dir.filePath("source")), cipher(dir.filePath("cipher"));
    const auto output=dir.filePath("output");
    auto description=describe(chunk+1);
    QVERIFY(put(source.fileName(),QByteArray(description.size,'x')));
    QVERIFY(source.open(QIODevice::ReadOnly));
    Key key;
    const auto once=[](qint64 pos,qint64){ return pos==0; };
    QCOMPARE(Codec::seal(source,cipher.fileName(),description,key,once),Error::Cancelled);
    QVERIFY(key.view().isEmpty());
    QVERIFY(!cipher.exists());
    QVERIFY(source.seek(0));
    QCOMPARE(Codec::seal(source,cipher.fileName(),description,key),Error::Ok);
    QVERIFY(cipher.open(QIODevice::ReadOnly));
    QCOMPARE(Codec::open(cipher,output,description,key,once),Error::Cancelled);
    QVERIFY(!QFile::exists(output));
}

void AttachmentsTest::storage() {
    QTemporaryDir dir;
    QFile source(dir.filePath("source"));
    Key key;
    const auto output=dir.filePath("missing/target");
    auto description=describe(0);
    QCOMPARE(Codec::seal(source,output,description,key),Error::Read);
    QVERIFY(put(source.fileName(),""));
    QVERIFY(source.open(QIODevice::ReadOnly));
    QCOMPARE(Codec::seal(source,source.fileName(),description,key),Error::Write);
    QCOMPARE(Codec::seal(source,output,description,key),Error::Write);
    QCOMPARE(Codec::sealedSize(limit+1),-1);
    description.size=limit+1;
    QCOMPARE(Codec::seal(source,output,description,key),Error::Description);
    description.size=1;
    QCOMPARE(Codec::seal(source,output,description,key),Error::Read);
    QVERIFY(key.view().isEmpty());
}

void AttachmentsTest::freshKeys() {
    QTemporaryDir dir;
    QFile source(dir.filePath("source"));
    QVERIFY(put(source.fileName(),""));
    QVERIFY(source.open(QIODevice::ReadOnly));
    const auto description=describe(0);
    Key first,second;
    QCOMPARE(Codec::seal(source,dir.filePath("one"),description,first),Error::Ok);
    QVERIFY(source.seek(0));
    QCOMPARE(Codec::seal(source,dir.filePath("two"),description,second),Error::Ok);
    QVERIFY(first.view()!=second.view());
    QVERIFY(source.seek(0));
    QCOMPARE(Codec::seal(source,dir.filePath("three"),description,second),Error::Key);
}

QTEST_GUILESS_MAIN(AttachmentsTest)
#include "attachments.moc"
