#include "rows.h"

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
