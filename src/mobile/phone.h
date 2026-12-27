#pragma once

#include <QObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QUrl>
#include <memory>

class Guard;
class Panel;
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
namespace Apple { struct Drop; struct Picker; }
#endif

class Phone final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool apple READ apple CONSTANT)
    Q_PROPERTY(qreal scale READ scale NOTIFY changed)
    Q_PROPERTY(bool reduced READ reduced NOTIFY changed)
    Q_PROPERTY(bool notifications READ notifications NOTIFY changed)
    Q_PROPERTY(bool needsLocal READ needsLocal NOTIFY changed)
    Q_PROPERTY(QString host READ host CONSTANT)
    Q_PROPERTY(int port READ port CONSTANT)
    Q_PROPERTY(int mode READ mode CONSTANT)
    Q_PROPERTY(bool local READ local CONSTANT)
    Q_PROPERTY(QString username READ username CONSTANT)
    Q_PROPERTY(QStringList prints READ prints NOTIFY changed)
    Q_PROPERTY(bool selectedRoot READ selectedRoot NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool pending READ pending NOTIFY changed)
    Q_PROPERTY(int available READ available NOTIFY resized)
public:
    Phone(const QString &root,Guard &guard);
    bool prepare();
    bool trust(const QString &source);
    QString profile() const;
    QString host() const;
    int port() const;
    int mode() const;
    bool local() const;
    QString username() const;
    bool apple() const;
    QStringList prints() const;
    bool selectedRoot() const { return !chosen.isEmpty() && chosen!=certificate(); }
    void cancelSelection();
    void discardRoot() {
        if (chosen.isEmpty() && task!="certificate") return;
        chosen.clear();
        if (task=="certificate") reset();
        else emit changed();
    }
    qreal scale() const;
    bool reduced() const;
    bool notifications() const;
    bool needsLocal() const;
    Q_INVOKABLE void allowLocal();
    int available() const;
    bool busy() const { return !task.isEmpty(); }
    bool pending() const { return task=="pending"; }
    void bind(Panel *panel);
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
    void drop(std::shared_ptr<Apple::Drop> offer);
    QVariantList selection() const { return picked; }
#endif
    Q_INVOKABLE void appearance(int mode);
    Q_INVOKABLE void minimize();
    Q_INVOKABLE void request();
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE void login(QString user,QString password,QString name,int action,QString code);
    Q_INVOKABLE void choose(QString kind,QString key={});
    Q_INVOKABLE void receive(QString id,QString name,bool preview);
    Q_INVOKABLE void resume(bool cancel);
    Q_INVOKABLE void release(int step);
    Q_INVOKABLE void savePreview();
    Q_INVOKABLE void configure(int type,QString address,int number);
    Q_INVOKABLE void probe();
    Q_INVOKABLE void level(int value);
    Q_INVOKABLE int level() const;
    void selected(const QString &uri);
    void protect();
    void network(bool available);
signals:
    void changed();
    void resized();
    void back();
    void reload();
    void display(QUrl source,QString name,bool previous,bool next);
    void toast(QString text);
    void tested(bool ok,QString issue);
private:
    QString certificate() const;
    QString location(bool bound) const;
    QByteArray previous;
    void attach();
    void alert(const QString &text);
    void dismiss();
    void imported(bool ok,bool save);
    void reset();
    void finish(bool ok);
    QVariantMap adjacent(int step) const;
    void picker(const QString &mime,const QString &name={});
    QString root;
    QSettings settings;
    Guard &guard;
    Panel *panel=nullptr;
    QString task,destination,key,path,chosen,digits,waiting,message;
    std::shared_ptr<QTemporaryDir> folder;
#if defined(CIPHERCHAT_NATIVE) && defined(Q_OS_IOS)
    void closePicker();
    std::shared_ptr<Apple::Picker> dialog;
    std::shared_ptr<Apple::Drop> supply;
    QList<QUrl> files;
    QVariantList picked;
#endif
    int revision=0;
};
