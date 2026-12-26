#pragma once
#include <QAbstractListModel>
#include <QVariantMap>

class Rows : public QAbstractListModel {
public:
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : rows.size(); }
    QVariant data(const QModelIndex &index, int role) const override {
        return role == Qt::UserRole && index.isValid() && index.row() < rows.size() ? rows.at(index.row()) : QVariant{};
    }
    QHash<int,QByteArray> roleNames() const override { return {{Qt::UserRole, "entry"}}; }
    void reconcile(const QList<QVariantMap> &items);
    void present(const QList<QVariantMap> &items,bool live);
    void replace(const QList<QVariantMap> &items);
    void append(const QVariantMap &item);
    void update(int index, const QVariantMap &item);
private:
    QList<QVariantMap> rows;
};
