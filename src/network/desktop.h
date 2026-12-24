#pragma once
#include "network.h"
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

class Desktop : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool accounts READ accounts CONSTANT)
    Q_PROPERTY(bool secure READ secure CONSTANT)
    Q_PROPERTY(bool reading READ isReading WRITE setReading)
    Q_PROPERTY(QString state MEMBER state NOTIFY changed)
    Q_PROPERTY(QString notice MEMBER notice NOTIFY changed)
    Q_PROPERTY(QString nick MEMBER nick NOTIFY changed)
    Q_PROPERTY(QString peer MEMBER peer NOTIFY changed)
    Q_PROPERTY(Rows* people READ contacts CONSTANT)
    Q_PROPERTY(Rows* messages READ timeline CONSTANT)
public:
    bool accounts() const { return false; }
    Desktop();
    bool secure() const { return false; }
    bool isReading() const { return reading; }
    void setReading(bool value);
    Rows *contacts() { return &roster; }
    Rows *timeline() { return &feed; }
    Q_INVOKABLE void login(QString host, int port, QString ca, QString name);
    Q_INVOKABLE void logout() { client.close(); }
    Q_INVOKABLE void select(QString name);
    Q_INVOKABLE void send(QString body);
signals:
    void changed();
    void endpoint(QString address, int number, QString certificate, QString nickname);
private:
    void refresh();
    void add(const QString &name, QVariantMap item);
    ChatClient client;
    Rows roster, feed;
    QString state = "offline", notice, nick, peer;
    bool reading = false;
    QStringList online;
    QMap<QString,QList<QVariantMap>> history;
    QMap<QString,int> unread;
    QHash<QString,QPair<QString,int>> pending;
};
