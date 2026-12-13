#include "secure.h"
#include "accounts.h"
#include "blobstore.h"
#include "groupledger.h"

#include <QDateTime>
#include <QJsonDocument>

namespace {
QUuid uuid(const QJsonValue &value) {
    if (!value.isString()) return {};
    const auto text=value.toString();
    const QUuid id(text);
    return id.toString(QUuid::WithoutBraces)==text ? id : QUuid{};
}

GroupMember member(const QJsonObject &profile) {
    return {uuid(profile.value("account")),profile.value("device").toInt(),
            profile.value("generation").toInteger(),
            QByteArray::fromBase64(profile.value("key").toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors)};
}
}

void SecureRouter::attachment(ClientSession &session,const Message &message,const GroupMember &actor) {
    auto fields=message.fields;
    const auto request=fields.take("req");
    const auto id=uuid(fields.value("id"));
    const auto now=QDateTime::currentSecsSinceEpoch();
    const auto send=[&](const QString &type,QJsonObject reply) {
        reply.insert("id",id.toString(QUuid::WithoutBraces));
        if (request.isString()) reply.insert("req",request);
        if (!Protocol::write(*session.socket,{type,reply}))
            QMetaObject::invokeMethod(session.socket,&QSslSocket::abort,Qt::QueuedConnection);
    };
    const auto fail=[&](const QString &reason) { send("error",{{"code",reason}}); };
    const auto saved=[&](const QString &reason) {
        if (reason.isEmpty()) send("blob_ack",{});
        else fail(reason);
    };
    if (id.isNull() || (!request.isUndefined() && uuid(request).isNull())) return fail("blob_invalid");

    const auto authorized=[&](const GroupMember &owner,const GroupMember &peer,const QJsonArray &context,bool past) {
        if (!owner.valid() || !peer.valid() || owner.account==peer.account ||
            member(accounts->profile(owner.account))!=owner || member(accounts->profile(peer.account))!=peer ||
            !accounts->friends(owner.account,peer.account)) return false;
        if (context.isEmpty()) return true;
        const auto group=Device::Group::decode(context);
        return groups && group && groups->authorize(*group,owner,peer,past,false).isEmpty();
    };

    const bool restart=fields.value("restart")==true;
    if (message.type=="blob_begin" && fields.size()==4+int(restart) && fields.value("peers").isArray() &&
        fields.value("group").isArray()) {
        const auto peers=fields.value("peers").toArray(), context=fields.value("group").toArray();
        if (peers.isEmpty() || peers.size()>(context.isEmpty() ? 1 : 19)) return fail("blob_invalid");
        QSet<QUuid> seen;
        QJsonArray targets;
        for (const auto &value : peers) {
            const auto key=uuid(value);
            if (key.isNull() || seen.contains(key)) return fail("blob_invalid");
            seen.insert(key);
            const auto peer=member(accounts->profile(key));
            if (!authorized(actor,peer,context,false)) return fail("blob_unavailable");
            targets.append(QJsonValue(peer.encode()));
        }
        const QJsonObject route{{"sender",actor.encode()},{"group",context},{"targets",targets}};
        const auto binding=QJsonDocument(route).toJson(QJsonDocument::Compact);
        const auto length=fields.value("bytes").toInteger(-1);
        if (restart) {
            const auto existing=blobs->lookup(id,now);
            if (existing.owner==actor.account && existing.route==binding && existing.size==length)
                return send("blob_ack",{{"committed",true}});
        }
        return saved(blobs->begin(actor.account,id,length,binding,now,restart));
    }

    const bool upload=message.type=="blob_chunk" || message.type=="blob_finish" || message.type=="blob_cancel";
    const auto record=upload ? blobs->pending(actor.account,id,now) : blobs->lookup(id,now);
    const auto route=QJsonDocument::fromJson(record.route).object();
    const auto owner=GroupMember::decode(route.value("sender").toArray());
    if (!owner || (upload && actor!=*owner)) return fail("blob_unavailable");
    if (message.type=="blob_chunk" && fields.size()==3 && fields.value("data").isString()) {
        const auto data=QByteArray::fromBase64(fields.value("data").toString().toLatin1(),
                                               QByteArray::AbortOnBase64DecodingErrors);
        return saved(blobs->append(actor.account,id,fields.value("offset").toInteger(-1),data));
    }
    if (message.type=="blob_cancel" && fields.size()==1)
        return saved(blobs->cancel(actor.account,id) ? QString{} : QStringLiteral("blob_storage"));

    const auto context=route.value("group").toArray();
    const auto targets=route.value("targets").toArray();
    if (message.type=="blob_finish" && fields.size()==1) {
        for (const auto &value : targets) {
            const auto peer=GroupMember::decode(value.toArray());
            if (!peer || !authorized(actor,*peer,context,false)) return fail("blob_unavailable");
        }
        return saved(blobs->finish(actor.account,id,now));
    }

    const bool stat=message.type=="blob_stat" && fields.size()==1;
    const bool read=message.type=="blob_read" && fields.size()==2;
    if (!stat && !read) return fail("blob_invalid");
    bool permitted=false;
    for (const auto &value : targets) {
        const auto peer=GroupMember::decode(value.toArray());
        if (peer && (actor==*owner || actor==*peer) && authorized(*owner,*peer,context,true)) {
            permitted=true;
            break;
        }
    }
    if (!permitted) return fail("blob_unavailable");
    if (stat) return send("blob_info",{{"bytes",record.size}});
    const auto offset=fields.value("offset").toInteger(-1);
    if (offset<0 || offset>=record.size) return fail("blob_range");
    const auto data=blobs->read(id,record,offset);
    if (data.isEmpty()) return fail("blob_storage");
    send("blob_data",{{"offset",offset},{"data",QString::fromLatin1(data.toBase64())}});
}
