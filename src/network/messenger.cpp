#include "messenger.h"
#include "secure.h"

namespace {
QString token(const QUuid &id) { return id.toString(QUuid::WithoutBraces); }
QString pack(const QByteArray &bytes) { return QString::fromLatin1(bytes.toBase64()); }
QByteArray unpack(const QJsonValue &v) {
    return QByteArray::fromBase64(v.toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
}
}

Messenger::Messenger(const QString &path) : device(path) {
    connect(&socket,&QSslSocket::encrypted,this,[this] {
        phase = 2;
        if (!write("hello",profile)) stop("hello_failed");
    });
    connect(&socket,&QSslSocket::readyRead,this,[this] {
        while (phase && socket.bytesAvailable()) {
            Message message;
            auto status = protocol.next(socket,message);
            if (status == Protocol::More) return;
            if (status == Protocol::Invalid) return stop("invalid_frame");
            frame(message);
        }
    });
    connect(&socket,&QSslSocket::disconnected,this,[this]{ stop("disconnected"); });
    connect(&socket,&QSslSocket::errorOccurred,this,[this]{ stop(socket.errorString()); });
    connect(&timer,&QTimer::timeout,this,[this] {
        if (phase != 4) return stop("connection_timeout");
        for (const auto &id : pending.keys()) if (pending.value(id).hasExpired()) {
            pending.remove(id); emit result(id,false,reliable ? "delivery_unknown" : "ack_timeout");
        }
        for (const auto &id : drafts.keys()) if (drafts.value(id).deadline.hasExpired()) {
            const auto draft = drafts.take(id);
            if (requests.value(draft.peer) == id) requests.remove(draft.peer);
            emit result(id,false,"session_timeout");
        }
    });
}

void Messenger::login(QString host, quint16 port, QString ca, QString name) {
    if (phase) return;
    if (!device.ready()) { emit stopped("device_storage_unavailable"); return; }
    const auto roots = QSslCertificate::fromPath(ca);
    if (roots.isEmpty()) { emit stopped("invalid_ca"); return; }
    const auto key = device.identity();
    if (!key.ok()) { emit stopped("identity_unavailable"); return; }
    auto config = QSslConfiguration::defaultConfiguration();
    config.setProtocol(QSsl::TlsV1_3);
    config.setCaCertificates(roots);
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    socket.setSslConfiguration(config);
    socket.setReadBufferSize(2 * Protocol::limit);
    profile = {{"account",address()},{"device",device.address().device},{"name",name},{"key",pack(key.data)}};
    phase = 1;
    protocol = {};
    timer.start(5000);
    socket.connectToHostEncrypted(host,port);
}
void Messenger::loginAccount(QString host, quint16 port, QString ca, QString name, QString user,
                             QString password, bool create) {
    if (phase) return;
    credentials = {{"username",user},{"password",password},{"mode",create ? "register" : "login"}};
    login(host,port,ca,name.isEmpty() ? user : name);
    if (!phase) credentials = {};
}
void Messenger::changePassword(QString previous, QString password) {
    if (phase != 4 || !write("password",{{"previous",previous},{"password",password}}))
        emit notice("account_unavailable");
}
void Messenger::accountAction(QString type,QJsonObject fields) {
    if (phase!=4 || !write(type,fields)) emit notice("account_unavailable");
}
QString Messenger::address() const { return token(device.address().account); }
bool Messenger::write(QString type,QJsonObject fields) { return Protocol::write(socket,{type,fields}); }
void Messenger::logout() { stop("closed"); }
void Messenger::stop(const QString &reason) {
    if (!phase) return;
    phase = 0;
    timer.stop();
    socket.abort();
    for (const auto &id : pending.keys()) emit result(id,false,reliable ? "delivery_unknown" : reason);
    for (const auto &id : drafts.keys()) emit result(id,false,reason);
    pending.clear(); drafts.clear(); requests.clear(); held.clear(); people.clear(); conflicts.clear();
    credentials = {};
    receipts.clear(); resumed.clear(); reliable=false;
    emit stopped(reason);
}
CryptoEngine::Endpoint Messenger::endpoint(const QString &account) const {
    return {QUuid(account),quint8(people.value(account).value("device").toInt())};
}
QString Messenger::number(const QString &account) {
    if (conflicts.contains(account) || !people.contains(account)) return {};
    return QString::fromLatin1(device.number(endpoint(account)).data);
}
QString Messenger::trust(const QString &account) {
    if (conflicts.contains(account)) return "changed";
    if (!people.contains(account) || number(account).isEmpty()) return "new";
    return device.verified(endpoint(account)) ? "verified" : "unverified";
}
bool Messenger::session(const QString &account) {
    return people.contains(account) && !conflicts.contains(account) && device.session(endpoint(account));
}
bool Messenger::verify(const QString &account,const QString &expected) {
    if (!people.contains(account) || conflicts.contains(account) ||
        !device.verify(endpoint(account),expected.toLatin1())) return false;
    emit updated(); return true;
}
bool Messenger::accept(const QString &account) {
    if (!people.contains(account) || conflicts.contains(account)) return false;
    if (!device.trust(endpoint(account),unpack(people.value(account).value("key"))).ok()) return false;
    for (const auto &message : held.take(account)) frame(message);
    emit updated(); return true;
}
void Messenger::stock() {
    auto bundle = device.issue();
    if (!bundle.ok() || !write("upload",{{"bundle",pack(bundle.data)}})) emit notice("prekey_upload_failed");
}
void Messenger::frame(const Message &message) {
    const auto &f = message.fields;
    const auto id = f.value("id").toString(), from = f.value("from").toString();
    if (message.type == "error") {
        const auto code = f.value("code").toString();
        if (phase != 4) return stop(code);
        if (drafts.contains(id)) {
            const auto peer = drafts.value(id).peer;
            requests.remove(peer);
            for (const auto &key : drafts.keys()) if (drafts.value(key).peer == peer) {
                drafts.remove(key); emit result(key,false,code);
            }
        } else if (pending.remove(id)) emit result(id,false,code);
        else emit notice(code);
        return;
    }
    if (phase == 2 && message.type == "challenge") {
        const auto nonce = unpack(f.value("nonce"));
        if (nonce.size() != 32) return stop("invalid_challenge");
        auto proof = device.sign(SecureRouter::digest(profile,nonce,socket.peerCertificate()));
        phase = 3;
        auto fields = std::exchange(credentials,{});
        fields.insert("signature",pack(proof.data));
        if (!proof.ok() || !write("proof",fields)) stop("proof_failed");
        return;
    }
    if (phase == 3 && message.type == "welcome") {
        const int available = f.value("stock").toInt(-1);
        if (available < 0) return stop("invalid_inventory");
        phase = 4;
        reliable=f.value("reliable").toBool();
        if (f.value("profile").isObject()) emit signedIn(f.value("profile").toObject());
        timer.start(200);
        for (int i = available; i < 2; ++i) stock();
        emit online(); return;
    }
    if (phase != 4) return stop("invalid_response");
    if (message.type == "account_result") { emit notice(f.value("code").toString()); return; }
    if (message.type == "profile_result") { emit signedIn(f.value("profile").toObject()); return; }
    if (message.type == "social" || message.type == "search_result") { emit accountEvent(message.type,f); return; }
    if (message.type == "published") return;
    if (message.type == "roster") {
        const auto list = f.value("devices").toArray();
        if (!f.value("devices").isArray() || list.size() > 128) return stop("invalid_roster");
        QMap<QString,QJsonObject> next;
        QJsonArray contacts;
        for (const auto &item : list) {
            const auto row = item.toObject();
            const auto account = row.value("account").toString();
            if (account == address()) continue;
            const auto ep = CryptoEngine::Endpoint{QUuid(account),quint8(row.value("device").toInt())};
            if (ep.account.isNull() || row.value("device").toInt() < 1 || row.value("device").toInt() > 127 ||
                token(ep.account) != account || next.contains(account) || unpack(row.value("key")).size() != 33)
                return stop("invalid_roster");
            next.insert(account,row);
            if ((people.contains(account) && (people.value(account).value("key") != row.value("key") || people.value(account).value("device") != row.value("device"))) || device.check(ep,unpack(row.value("key"))) == "changed")
                conflicts.insert(account);
            contacts.append(row);
        }
        people = next;
        emit roster(contacts); emit updated();
        if (reliable) {
            const auto queue=device.pending();
            for (auto it=queue.constBegin(); it!=queue.constEnd(); ++it) {
                const auto peer=it.value().toObject().value("to").toString().section('/',0,0);
                if (!resumed.contains(it.key()) && retry(peer,it.key())) resumed.insert(it.key());
            }
        }
        return;
    }
    if (message.type == "ack") {
        if (receipts.contains(id)) {
            const auto receipt=receipts.take(id);
            if (!write("consume",{{"from",receipt.first},{"id",receipt.second}})) emit notice("receipt_pending");
        }
        if (pending.remove(id)) {
            emit result(id,true,f.value("state").toString());
        }
        return;
    }
    if (message.type == "bundle") {
        if (requests.value(from) != id || !drafts.contains(id) || conflicts.contains(from)) return stop("unexpected_bundle");
        requests.remove(from);
        const bool ok = device.establish(endpoint(from),unpack(f.value("material"))).ok();
        auto keys = drafts.keys();
        std::sort(keys.begin(),keys.end(),[this](const QString &a,const QString &b){
            return drafts.value(a).position < drafts.value(b).position;
        });
        for (const auto &key : keys) if (drafts.value(key).peer == from) {
            const auto draft = drafts.take(key);
            if (ok) transmit(from,key,draft.body); else emit result(key,false,"session_failed");
        }
        emit updated(); return;
    }
    if (message.type == "sealed") {
        if (!people.contains(from) || conflicts.contains(from) || QUuid(id).isNull()) {
            emit notice("identity_conflict"); return;
        }
        if (device.check(endpoint(from),unpack(people.value(from).value("key"))) != "known") {
            if (held[from].size() >= (reliable ? 8 : 4) || held.size() > 32) return stop("unaccepted_message_limit");
            held[from].append(message); emit notice("first_contact"); return;
        }
        const auto cipher = unpack(f.value("cipher"));
        Device::Receipt receipt;
        auto result = device.open(endpoint(from),QUuid(id),cipher,&receipt);
        if (!receipt.cipher.isEmpty()) {
            if (write("sealed",{{"to",from},{"id",token(receipt.id)},{"cipher",pack(receipt.cipher)}})) {
                if (reliable) receipts.insert(token(receipt.id),{from,id});
            } else emit notice("receipt_pending");
        } else if (reliable && (receipt.delivered || result.error == CryptoEngine::Error::Duplicate)) {
            if (!write("consume",{{"from",from},{"id",id}})) emit notice("receipt_pending");
        }
        if (receipt.delivered) { emit delivered(token(receipt.original)); return; }
        if (result.error == CryptoEngine::Error::Duplicate && !receipt.cipher.isEmpty()) return;
        if (!result.ok()) { emit notice(result.error == CryptoEngine::Error::Duplicate ? "duplicate" : "decrypt_failed"); return; }
        emit received(from,QString::fromUtf8(result.data));
        emit receivedMessage(from,id,QString::fromUtf8(result.data));
        if (!cipher.isEmpty() && cipher.front() == 3) {
            if (!replenished.contains(from) && replenished.size() < 512) { replenished.insert(from); stock(); }
        }
        emit updated(); return;
    }
    stop("invalid_response");
}
QString Messenger::send(const QString &account,const QString &text,QString id) {
    if (id.isEmpty()) id = token(QUuid::createUuid());
    if (phase != 4 || !people.contains(account) || conflicts.contains(account) || device.check(endpoint(account),unpack(people.value(account).value("key"))) != "known" ||
        text.isEmpty() || text.toUtf8().size() > 8192 || drafts.size()+pending.size() >= 128) {
        emit result(id,false,"trust_or_connection_required"); return id;
    }
    if (session(account)) transmit(account,id,text);
    else {
        drafts.insert(id,{account,text,QDeadlineTimer(5000),++sequence});
        if (!requests.contains(account)) {
            requests.insert(account,id);
            if (!write("claim",{{"to",account},{"id",id}})) {
                requests.remove(account); drafts.remove(id); emit result(id,false,"claim_failed");
            }
        }
    }
    return id;
}
void Messenger::transmit(const QString &account,const QString &id,const QString &body) {
    auto cipher = device.seal(endpoint(account),QUuid(id),body.toUtf8());
    if (!cipher.ok() || !retry(account,id)) emit result(id,false,"encrypt_or_write_failed");
}
bool Messenger::retry(const QString &account,const QString &id) {
    if (phase != 4 || !people.contains(account) || conflicts.contains(account)) return false;
    const auto bytes = device.retry(endpoint(account),QUuid(id));
    if (bytes.isEmpty() || !write("sealed",{{"to",account},{"id",id},{"cipher",pack(bytes)}})) return false;
    pending.insert(id,QDeadlineTimer(5000)); return true;
}
