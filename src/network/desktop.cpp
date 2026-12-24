#include "desktop.h"
#include <QDateTime>

void Rows::reconcile(const QList<QVariantMap> &items) {
    for (int i=0;i<items.size();++i) {
        if (i==rows.size()) {
            beginInsertRows({},i,items.size()-1);
            rows.append(items.mid(i));
            endInsertRows();
            return;
        }
        const auto &item=items.at(i);
        const auto key=item.value(QStringLiteral("key"));
        int j=i;
        while (j<rows.size() && rows.at(j).value(QStringLiteral("key"))!=key) ++j;
        if (j==rows.size()) {
            beginInsertRows({},i,i);
            rows.insert(i,item);
            endInsertRows();
            continue;
        }
        if (j!=i) {
            beginMoveRows({},j,j,{},i);
            rows.move(j,i);
            endMoveRows();
        }
        if (rows.at(i)!=item) update(i,item);
    }
    if (rows.size()>items.size()) {
        beginRemoveRows({},items.size(),rows.size()-1);
        rows.resize(items.size());
        endRemoveRows();
    }
}

// 只为实时追加发出插入信号，补历史和换会话保持静态。
void Rows::present(const QList<QVariantMap> &items,bool live) {
    using namespace Qt::Literals::StringLiterals;
    if (items.size()<rows.size() || (!live && items.size()!=rows.size())) return replace(items);
    for (int i=0;i<rows.size();++i) {
        const auto &old=rows.at(i);
        const auto &next=items.at(i);
        if (old.isSharedWith(next)) continue;
        if (old.value(u"id"_s)!=next.value(u"id"_s) || old.value(u"account"_s)!=next.value(u"account"_s) ||
            old.value(u"mine"_s)!=next.value(u"mine"_s) || old.value(u"author"_s)!=next.value(u"author"_s))
            return replace(items);
    }
    for (int i=0;i<rows.size();++i)
        if (rows.at(i)!=items.at(i)) update(i,items.at(i));
    if (items.size()>rows.size()) {
        beginInsertRows({},rows.size(),items.size()-1);
        rows.append(items.mid(rows.size()));
        endInsertRows();
    }
}

void Rows::replace(const QList<QVariantMap> &items) {
    if (rows == items) return;
    beginResetModel();
    rows = items;
    endResetModel();
}
void Rows::append(const QVariantMap &item) {
    beginInsertRows({}, rows.size(), rows.size());
    rows.append(item);
    endInsertRows();
}
void Rows::update(int i, const QVariantMap &item) {
    rows[i] = item;
    emit dataChanged(index(i), index(i));
}

Desktop::Desktop() {
    connect(&client, &ChatClient::online, this, [this] { state = "online"; emit changed(); });
    connect(&client, &ChatClient::users, this, [this](QStringList list) {
        list.removeAll(nick);
        online = list;
        refresh();
    });
    connect(&client, &ChatClient::received, this, [this](QString from, QString body) {
        if (!reading || peer != from) ++unread[from];
        add(from, {{"sender",from},{"body",body},{"mine",false},{"status",""}});
    });
    connect(&client, &ChatClient::result, this, [this](QString id, bool accepted, QString reason) {
        if (!pending.contains(id)) return;
        auto [name, i] = pending.take(id);
        auto &item = history[name][i];
        item["mark"]=accepted ? "saved" : "failed";
        item["status"] = accepted ? QStringLiteral("服务器已确认") : QStringLiteral("发送失败 · ") + reason;
        if (peer == name) feed.update(i, item);
    }, Qt::QueuedConnection);
    connect(&client, &ChatClient::stopped, this, [this](QString reason) {
        state = "offline";
        notice = reason == "closed" ? QString{} : reason;
        online.clear();
        refresh();
        emit changed();
    });
}
void Desktop::login(QString host, int port, QString ca, QString name) {
    if (state != "offline") return;
    if (host.trimmed().isEmpty() || port < 1 || port > 65535 || name.trimmed().isEmpty() || ca.trimmed().isEmpty()) {
        notice = "请填写地址、有效端口、CA 证书路径和昵称";
        emit changed();
        return;
    }
    history.clear(); pending.clear(); unread.clear(); peer.clear(); feed.replace({}); refresh();
    nick = name.trimmed();
    emit endpoint(host.trimmed(), port, ca.trimmed(), nick);
    notice.clear();
    state = "connecting";
    emit changed();
    client.open(host.trimmed(), port, ca.trimmed(), nick);
}
void Desktop::refresh() {
    QStringList names = online;
    for (const auto &name : history.keys()) if (!names.contains(name)) names.append(name);
    names.sort();
    QList<QVariantMap> rows;
    for (const auto &name : names)
        rows.append({{"name",name},{"online",online.contains(name)},{"unread",unread.value(name)}});
    roster.replace(rows);
}
void Desktop::setReading(bool value) {
    reading = value;
    if (reading && unread.remove(peer)) refresh();
}
void Desktop::select(QString name) {
    peer = name;
    unread.remove(peer);
    feed.replace(history.value(peer));
    refresh();
    emit changed();
}
void Desktop::add(const QString &name, QVariantMap item) {
    item["time"] = QDateTime::currentDateTime().toString("HH:mm:ss");
    history[name].append(item);
    if (name == peer) feed.append(item);
    refresh();
}
void Desktop::send(QString body) {
    if (peer.isEmpty() || body.trimmed().isEmpty()) return;
    const auto id = client.send(peer, body);
    pending.insert(id, {peer, int(history[peer].size())});
    add(peer, {{"sender",nick},{"body",body},{"mine",true},{"status","等待服务器确认"}});
}
