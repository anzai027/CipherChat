#pragma once
#include <atomic>
#include <QDate>
#include "rows.h"
#include "art.h"
#include "previews.h"
#include "messenger.h"

class Panel final : public QObject {
    Q_OBJECT
    friend class VisualTest;
    Q_PROPERTY(Art* art READ artwork CONSTANT)
    Q_PROPERTY(QUrl preferences MEMBER preferences CONSTANT)
    Q_PROPERTY(bool bundled READ bundled CONSTANT)
    Q_PROPERTY(QString azure READ azure CONSTANT)
    Q_PROPERTY(bool accounts READ accounts CONSTANT)
    Q_PROPERTY(QVariantMap security MEMBER security NOTIFY changed)
    Q_PROPERTY(int notification MEMBER notification)
    Q_PROPERTY(QVariantMap profile MEMBER profile NOTIFY changed)
    Q_PROPERTY(QVariantMap match MEMBER match NOTIFY changed)
    Q_PROPERTY(bool searched MEMBER searched NOTIFY changed)
    Q_PROPERTY(QString keyword READ keyword NOTIFY changed)
    Q_PROPERTY(bool looking MEMBER looking NOTIFY changed)
    Q_PROPERTY(bool searchFailed MEMBER searchFailed NOTIFY changed)
    Q_PROPERTY(QVariantMap contact READ contact NOTIFY changed)
    Q_PROPERTY(bool contactsReady MEMBER listed NOTIFY changed)
    Q_PROPERTY(QVariantList requests MEMBER requests NOTIFY changed)
    Q_PROPERTY(QVariantList blocks MEMBER blocks NOTIFY changed)
    Q_PROPERTY(QVariantList matches MEMBER matches NOTIFY changed)
    Q_PROPERTY(QString quote MEMBER quote NOTIFY changed)
    Q_PROPERTY(QString recipientName READ recipientName NOTIFY changed)
    Q_PROPERTY(bool older READ older NOTIFY changed)
    Q_PROPERTY(bool detached READ detached NOTIFY changed)
    Q_PROPERTY(bool moreMatches READ moreMatches NOTIFY changed)
    Q_PROPERTY(bool secure READ secure CONSTANT)
    Q_PROPERTY(bool reading READ isReading WRITE setReading NOTIFY changed)
    Q_PROPERTY(QString state MEMBER state NOTIFY changed)
    Q_PROPERTY(QString nick MEMBER nick NOTIFY changed)
    Q_PROPERTY(QString notice MEMBER notice NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(QString peer MEMBER peer NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString trust MEMBER trust NOTIFY changed)
    Q_PROPERTY(QString number MEMBER number NOTIFY changed)
    Q_PROPERTY(bool encrypted MEMBER encrypted NOTIFY changed)
    Q_PROPERTY(Rows* conversations READ conversations CONSTANT)
    Q_PROPERTY(Rows* people READ contacts CONSTANT)
    Q_PROPERTY(Rows* messages READ messages CONSTANT)
    Q_PROPERTY(bool groupsReady MEMBER roomsAvailable NOTIFY changed)
    Q_PROPERTY(bool groupSelected MEMBER roomSelected NOTIFY changed)
    Q_PROPERTY(QVariantMap group READ group NOTIFY changed)
    Q_PROPERTY(QVariantList groups READ groups NOTIFY changed)
    Q_PROPERTY(QVariantList groupFriends READ groupFriends NOTIFY changed)
    Q_PROPERTY(QVariantMap messageInfo MEMBER messageInfo NOTIFY changed)
    Q_PROPERTY(QVariantList targetDetails MEMBER targets NOTIFY changed)
    Q_PROPERTY(bool attachments MEMBER filesAvailable NOTIFY changed)
    Q_PROPERTY(double fraction MEMBER fraction NOTIFY changed)
    Q_PROPERTY(bool fileBusy MEMBER fileBusy NOTIFY changed)
    Q_PROPERTY(bool fileRetry MEMBER fileRetry NOTIFY changed)
    Q_PROPERTY(bool fileElsewhere READ fileElsewhere NOTIFY changed)
    Q_PROPERTY(QString fileStatus MEMBER fileStatus NOTIFY changed)
public:
    explicit Panel(const QString &path, bool accounts = false, const QString &folder = {});
    ~Panel() override;
    void bind(QQmlEngine &engine);
    Art *artwork() { return &images; }
    bool secure() const { return true; }
    bool bundled() const;
    Q_INVOKABLE QVariantMap address(QString text) const;
    static QString azure();
    Q_INVOKABLE QString local(QUrl url) const { return url.toLocalFile(); }
    bool accounts() const { return accountMode; }
    QString keyword() const { return completed || looking || searchFailed ? term : QString{}; }
    Rows *conversations() { return &inbox; }
    Q_INVOKABLE void filter(QString text,QString scope={});
    Q_INVOKABLE QVariantMap filtered(QString text,int index) const;
    Rows *contacts() { return &roster; }
    Rows *messages() { return &feed; }
    QString title() const { return roomSelected ? group().value("name").toString() : names.value(peer,peer); }
    QVariantMap contact() const;
    QVariantMap group() const;
    QVariantList groups() const;
    QVariantList groupFriends() const;
    bool older() const { return (pages.open ? pages.next : cursor)>0; }
    bool detached() const { return pages.gap; }
    bool moreMatches() const { return searchCursor>0; }
    bool isReading() const { return reading; }
    void setReading(bool value);
    void network(bool available);
    void suspend();
    Q_INVOKABLE void audit();
    Q_INVOKABLE void resetForm();
    Q_INVOKABLE bool validUsername(const QString &name) const;
    Q_INVOKABLE QString passwordIssue(const QString &password) const;
    Q_INVOKABLE void login(QString host,int port,QString ca,QString name);
    Q_INVOKABLE void loginAccount(QString host,int port,QString ca,QString name,
                                  QString user,QString password,bool create);
    Q_INVOKABLE void recoverAccount(QString host,int port,QString ca,QString user,QString password,QString code);
    Q_INVOKABLE void replaceContact(QString account);
    Q_INVOKABLE void changePassword(QString previous,QString password);
    Q_INVOKABLE void search(QString user);
    Q_INVOKABLE void relate(QString account,QString action);
    Q_INVOKABLE QString profileIssue(QString name,QString avatar,QString bio) const;
    Q_INVOKABLE void edit(QString name,QString avatar,QString bio);
    Q_INVOKABLE void olderHistory();
    Q_INVOKABLE void latestHistory();
    Q_INVOKABLE void searchHistory(QString search,bool more=false);
    Q_INVOKABLE bool openHit(QString text,int index);
    Q_INVOKABLE QVariantMap excerpt(const QString &body,const QString &word) const;
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void markRead(QString key);
    void follow(QString source,QString author,QString id);
    void erase(QString id,QString author);
    Q_INVOKABLE void clearConversation(QString key);
    Q_INVOKABLE void configure(QString key,bool pinned,bool muted);
    Q_INVOKABLE void settings(bool pinned,bool muted);
    Q_INVOKABLE void quoteMessage(QString id,QString text);
    QString recipientName() const { return senderName(original(quoted)); }
    Q_INVOKABLE QString reference(QString id,bool named=false) const;
    Q_INVOKABLE void logout();
    Q_INVOKABLE void select(QString account);
    Q_INVOKABLE void selectGroup(QString room);
    Q_INVOKABLE void prepareGroup();
    Q_INVOKABLE QString groupIssue(QString name,QString avatar) const;
    Q_INVOKABLE void createGroup(QString name,QString avatar,QStringList accounts);
    Q_INVOKABLE void groupAction(QString action,QString target={},QString name={},QString avatar={});
    QString problem() const;
    QString warning() const { return warnings.value(0); }
    Q_INVOKABLE void acknowledge();
    Q_INVOKABLE void groupDetails(QString id);
    Q_INVOKABLE void retryTarget(QString id);
    Q_INVOKABLE bool fitsMessage(const QString &text) const;
    Q_INVOKABLE bool send(QString body);
    bool submitting() const { return groupSubmitting; }
    Q_INVOKABLE bool resend(QString id,qint64 version=0);
    Q_INVOKABLE void accept();
    Q_INVOKABLE void verify(QString digits);
    Q_INVOKABLE void fingerprint(QString account,QString digits);
    Q_INVOKABLE void compare(QString account,QString digits,QUrl path,bool independent);
    Q_INVOKABLE void retry(QString id);
    Q_INVOKABLE QVariantMap suggestion(const QString &name) const;
    Q_INVOKABLE QString destination() const;
    Q_INVOKABLE QString checkFiles(const QList<QUrl> &urls) const;
    Q_INVOKABLE void submitFiles(const QList<QUrl> &urls,const QString &target);
    bool fileElsewhere() const { return !origin.isEmpty() && !peer.isEmpty() && origin!=selection(); }
    Q_INVOKABLE void sendFile(const QUrl &source);
    Q_INVOKABLE void saveFile(QString id,const QUrl &target);
    Q_INVOKABLE void cancelFile();
    Q_INVOKABLE void dismissFile() {
        if (!fileBusy && !fileRetry) { origin.clear(); fileStatus.clear(); emit changed(); }
    }
    Q_INVOKABLE void retryFile();
signals:
    void transferFinished(bool authenticated);
    void feedback(QString text,QString file={});
    void banner(QString text);
    void codeReady(QString account,QString digits,QString image);
    void compared(QString account,QString digits,bool matched);
    void endpoint(QString address,int port,QString ca,QString nick);
    void changed();
    void identitiesChanged();
    void located(int index,QString id,QString author,int offset,int length);
    void candidates(QStringList accounts);
    void roomCreated(QString room);
    void groupSent(QString room,QString text,bool accepted);
private:
    bool submit(const QString &body,const QString &reply);
    void refresh(bool live=false);
    void citations(QList<QVariantMap> &rows) const;
    void inspect();
    void append(QString account,QVariantMap row);
    void accountAction(QString type,QJsonObject fields);
    int position(const QList<QVariantMap> &rows,const QVariantMap &hit) const;
    struct Pages {
        QList<QVariantMap> rows;
        QVariantMap hit;
        qint64 next=0, request=0;
        bool open=false, gap=false;
    } pages;
    const QList<QVariantMap> &displayed() const;
    void prepend(qint64 next,const QList<QVariantMap> &batch);
    void updatePages(const QList<QVariantMap> &current);
    void load(qint64 before);
    void loadGroup(qint64 before,bool live=false,const QString &sent={});
    QList<QVariantMap> &records(const QString &id);
    QVariantMap conversation(const QString &key) const;
    void clear(const QString &id,bool group);
    void seen();
    bool room();
    const QString downloads;
    Art images;
    QThread thread;
    QObject *worker;
    Messenger *wire = nullptr;
    Rows roster,feed,inbox;
    struct Timeline {
        QDate day;
        QString target,owner,divider,person;
        QList<QVariantMap> source,formatted;
    } timeline;
    bool receipt(const QList<QVariantMap> &rows,qsizetype index);
    void present(QList<QVariantMap> rows,bool live);
    QString boundary;
    int incoming=0;
    QString needle,section;
    QList<QVariantMap> catalog;
    void list();
    bool filesAvailable=false,fileBusy=false,fileRetry=false;
    double fraction=-1;
    QString fileStatus,fileMessage,recipient,origin;
    QString selection() const { return (roomSelected ? "g/" : "p/")+peer; }
    void startFile(const QString &text);
    QList<QUrl> queue;
    void advance();
    QSet<QString> authenticatedFiles;
    Previews filePreviews;
    QList<QVariantMap> history;
    QMap<QString,QString> names;
    QMap<QString,QVariantMap> details;
    bool listed=false;
    QMap<QString,QVariantMap> rooms;
    void decorate(QVariantMap &row) const;
    QString pendingRoom,cachedRoom;
    quint64 revision=0;
    QVariantMap groupStats;
    QList<QVariantMap> groupRows;
    void describe();
    QVariantMap messageInfo;
    QVariantList targets;
    QString detailId;
    QStringList warnings;
    void report(const QString &code);
    QSet<QString> online, used;
    QMap<QString,int> unread;
    QVariantMap profile, match, statistics, security;
    int notification=2;
    void notify(const QString &room,const QString &from,const QString &text);
    QVariantMap original(const QString &id) const;
    QString senderName(const QVariantMap &message) const;
    void resetMatches();
    bool searched=false,completed=false,looking=false,searchFailed=false;
    QVariantList requests, blocks, matches;
    QString quoted, quote, term;
    qint64 cursor=0, searchCursor=0;
    QString nick, peer, notice, number, trust = "new", state = "offline";
    std::atomic_bool suspended{false};
    QUrl preferences;
    bool reading = false, encrypted = false, accountMode;
    bool roomSelected = false, roomsAvailable = false, groupSubmitting = false;
};
