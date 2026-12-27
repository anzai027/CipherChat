#pragma once

#include "vault.h"
#include <QJsonObject>
#include <QObject>
#include <QUrl>
#include <QVariantMap>

class QQmlEngine;

class Art final : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
    explicit Art(const QString &path);
    static void mount(QQmlEngine &engine);
    int revision() const { return serial; }
    Q_INVOKABLE QVariantMap badge(QString id, QString name, QString glyph) const;
    Q_INVOKABLE QString portrait(QString key) const;
    Q_INVOKABLE QString replace(QString key, QUrl source);
#ifndef CIPHERCHAT_NATIVE
    Q_INVOKABLE QString wallpaper(int style, bool dark) const;
#endif
signals:
    void changed();
private:
    Vault vault;
    QJsonObject pictures;
    bool valid = false;
    int serial = 0;
};
