#include "blobtransfer.h"
#include "attachment.h"
#include "blobstore.h"
#include "messenger.h"

BlobTransfer::BlobTransfer(Messenger &wire) : wire(wire) {
    connect(&wire,&Messenger::blobResult,this,&BlobTransfer::answer);
}

bool BlobTransfer::request(Step next,QString type,QJsonObject fields) {
    fields.insert("id",id.toString(QUuid::WithoutBraces));
    if (!wire.blobRequest(std::move(type),std::move(fields))) return false;
    step=next;
    return true;
}

bool BlobTransfer::upload(const QUuid &blob,const QString &cipher,const QJsonArray &peers,const QJsonArray &group,bool restart) {
    if (step!=Step::Idle || blob.isNull()) return false;
    auto file=std::make_unique<QFile>(cipher);
    if (!file->open(QIODevice::ReadOnly) || file->isSequential() ||
        file->size()<Attachment::Codec::sealedSize(0) ||
        file->size()>Attachment::Codec::sealedSize(Attachment::limit)) return false;
    id=blob;
    size=file->size();
    QJsonObject fields{{"bytes",size},{"peers",peers},{"group",group}};
    if (restart) fields.insert("restart",true);
    if (!request(Step::Begin,"blob_begin",fields)) return false;
    input=std::move(file);
    return true;
}

bool BlobTransfer::download(const QUuid &blob,qint64 length,const QString &staging) {
    if (step!=Step::Idle || blob.isNull() || length<Attachment::Codec::sealedSize(0) ||
        length>Attachment::Codec::sealedSize(Attachment::limit)) return false;
    auto file=std::make_unique<QSaveFile>(staging);
    if (!file->open(QIODevice::WriteOnly)) return false;
    id=blob;
    size=length;
    if (!request(Step::Stat,"blob_stat")) return false;
    output=std::move(file);
    return true;
}

void BlobTransfer::cancel() {
    if (step!=Step::Idle) cancelled=true;
}

void BlobTransfer::done(const QString &error) {
    const auto blob=id;
    input.reset();
    output.reset();
    step=Step::Idle;
    pos=sent=size=0;
    id={};
    cancelled=false;
    emit completed(blob,error);
}

void BlobTransfer::answer(const QString &type,const QJsonObject &fields) {
    if (step==Step::Idle || QUuid(fields.value("id").toString())!=id) return;
    if (step==Step::Cancel) return done("blob_cancelled");
    if (type=="error") return done(fields.value("code").toString("blob_unavailable"));
    if (step==Step::Finish) {
        if (type!="blob_ack") return done("blob_invalid");
        return done();
    }
    if (cancelled) {
        if (input && request(Step::Cancel,"blob_cancel")) return;
        return done("blob_cancelled");
    }
    if (step==Step::Begin || step==Step::Chunk) {
        if (type!="blob_ack") return done("blob_invalid");
        if (step==Step::Begin && fields.value("committed")==true) return done();
        pos+=sent;
    } else if (step==Step::Stat) {
        if (type!="blob_info" || fields.value("bytes").toInteger(-1)!=size) return done("blob_size");
    } else if (step==Step::Read) {
        const auto data=QByteArray::fromBase64(fields.value("data").toString().toLatin1(),
                                               QByteArray::AbortOnBase64DecodingErrors);
        if (type!="blob_data" || fields.value("offset").toInteger(-1)!=pos ||
            data.size()!=qMin(BlobStore::part,size-pos)) return done("blob_invalid");
        if (output->write(data)!=data.size()) return done("blob_storage");
        pos+=data.size();
    }
    emit progress(pos,size);
    if (cancelled && output) return done("blob_cancelled");
    if (output && pos==size) return done(output->commit() ? QString{} : QStringLiteral("blob_storage"));
    next();
}

void BlobTransfer::next() {
    if (cancelled) {
        if (input && request(Step::Cancel,"blob_cancel")) return;
        return done("blob_cancelled");
    }
    if (output) {
        if (!request(Step::Read,"blob_read",{{"offset",pos}})) done("blob_disconnected");
    } else if (pos==size) {
        if (!input->atEnd()) {
            if (request(Step::Cancel,"blob_cancel")) return;
            return done("blob_size");
        }
        if (!request(Step::Finish,"blob_finish")) done("blob_disconnected");
    } else {
        const auto expected=qMin(BlobStore::part,size-pos);
        const auto data=input->read(expected);
        if (data.size()!=expected) {
            if (request(Step::Cancel,"blob_cancel")) return;
            return done("blob_storage");
        }
        sent=data.size();
        if (!request(Step::Chunk,"blob_chunk",{{"offset",pos},{"data",QString::fromLatin1(data.toBase64())}}))
            done("blob_disconnected");
    }
}
