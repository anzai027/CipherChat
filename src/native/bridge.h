#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>
#include <functional>
#include <memory>
#include "guard.h"
#include "phone.h"
class Panel;
class Rows;

namespace Mobile {
using Output=std::function<void(const QByteArray &)>;

class Bridge final : public QObject {
public:
    explicit Bridge(QString folder,Output output);
    ~Bridge() override;
    void start();
    void call(const QByteArray &input);
    void focus(bool active,bool background);
#ifdef Q_OS_IOS
    void drop(std::shared_ptr<Apple::Drop> offer,const QString &key,int token);
#endif
    void touch();
    void request();
private:
    void reset();
    void refresh();
    void state();
    void update();
    void observe(Rows *rows);
    void add(QString type,QJsonArray values={});
    QString target() const;
    QJsonObject collect();
    void messages(QJsonObject &delta);
    void execute(const QString &cmd,const QJsonArray &args);
    void error(const QString &message);
    void replace();
    void wipe();

    QString root;
    Output publish;
    Guard guard;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<Phone> phone;
    std::unique_ptr<QSettings> prefs;
    QTimer timer;
    QJsonObject prior;
    QJsonArray events;
    QList<QVariantMap> feed;
    QString current,failure,pending,fingerprint;
    QJsonValue ticket;
    QStringList candidates;
    int epoch=0;
    bool full=true,dirty=true,active=false,signedIn=false;
    bool roster=true,threads=true,portraits=true,configured=false;
#ifdef Q_OS_IOS
    bool biometrics=false,inspect=true;
#endif
};
bool prepare(const QString &path);
}
