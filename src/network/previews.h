#pragma once

#include <QByteArray>
#include <QString>
#include <QSize>
#include <memory>

class QQmlEngine;

class Previews {
public:
    struct Link {
        QString data;
        QString source;
        QSize size;
    };
    Previews();
    void mount(QQmlEngine &engine);
    bool insert(const QString &key,const QByteArray &png);
    void remove(const QString &key);
    void clear(const QString &prefix={});
    Link value(const QString &key) const;
private:
    struct Store;
    class Provider;
    std::shared_ptr<Store> store;
};
