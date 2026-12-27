#pragma once
#include "device.h"
#include "history.h"
#include "groupbook.h"
#include "network.h"
#include <memory>

class Messenger final : public QObject {
    Q_OBJECT
public:
    explicit Messenger(const QString &path, bool archive = false);
    ~Messenger() override { socket.disconnect(this); timer.stop(); socket.abort(); }
    QJsonObject pendingMessages() const;
    void login(QString host, quint16 port, QString ca, QString name);
    void loginAccount(QString host, quint16 port, QString ca, QString name, QString user,
                      QString password, bool create);
    void recoverAccount(QString host,quint16 port,QString ca,QString user,QString password,QString code);
    void changePassword(QString previous, QString password);
    void accountAction(QString type, QJsonObject fields);
    bool blobRequest(QString type,QJsonObject fields);
    bool sendFile(const QString &room,bool group,const QString &source);
    bool saveFile(const QString &room,bool group,const QString &message,const QString &target);
    void cancelFile();
    bool retryFile();
    void listGroups();
    void syncGroup(const QString &room);
    void groupAction(const QString &room,const QString &action,const QString &target={},
                     const QString &name={},const QString &avatar={});
    QStringList invitees();
    void groupCreate(const QString &name,const QString &avatar,const QStringList &targets);
    bool groupsReady() const { return groups && groups->ready() && history && history->ready(); }
    bool attachmentsReady() const { return blobsReady && history && history->ready(); }
    struct BlobGroup { Device::Group context; QJsonArray peers; };
    std::optional<BlobGroup> groupAttachment(const QString &room);
    QString sendGroup(const QString &room,const QString &text,const QString &reply={},
                      const Device::Group *expected=nullptr);
    QString resendGroup(const QString &room,qint64 version,const QString &text,const QString &reply);
    bool retryGroup(const QString &id);
    QVariantMap groupHistory(const QString &room,qint64 before=0,const QString &search={},const QString &sent={});
    void groupSeen(const QString &room);
    void groupSettings(const QString &room,bool pinned,bool muted);
    bool groupClear(const QString &room);
    void logout();
    void network(bool available);
    QString send(const QString &account, const QString &text, QString id = {}, const QString &reply = {});
    QVariantMap historyPage(const QString &account,qint64 before,const QString &search={});
    QJsonArray cachedContacts() { return history ? history->contacts() : QJsonArray{}; }
    QVariantMap reference(const QString &peer,const QString &id,bool group);
    bool erase(const QString &peer,const QString &id,const QString &author,bool group);
    bool historyClear(const QString &account);
    void historySeen(const QString &account);
    void historySettings(const QString &account,bool pinned,bool muted);
    bool accept(const QString &account);
    bool replace(const QString &account);
    bool verify(const QString &account, const QString &number);
    bool retry(const QString &account, const QString &id);
    QByteArray scan(const QString &account,const QString &digits);
    bool compare(const QString &account,const QString &digits,const QByteArray &bytes);
    QString number(const QString &account);
    QString trust(const QString &account);
    bool session(const QString &account);
    QString address() const;
    QVariantMap security();
signals:
    void online();
    void incoming(QString room,QString from,QString text);
    void signedIn(QJsonObject profile);
    void accountEvent(QString type, QJsonObject fields);
    void blobResult(QString type,QJsonObject fields);
    void fileQueued(QString peer,QString id,QString name,QString media,qint64 bytes);
    void fileProgress(QString stage,qint64 bytes,qint64 total);
    void filePreview(QByteArray image);
    void outgoingImage(QString peer,QString id,QByteArray image);
    void fileComplete(QString stage,QString error);
    void groupSaved(QString room);
    void groupsChanged(QJsonArray rooms);
    void groupHistoryChanged(QString room,QString sent={});
    void groupSummaryChanged(QVariantMap summary);
    void roster(QJsonArray people);
    void notice(QString reason);
    void stopped(QString reason);
    void received(QString from, QString text);
    void receivedMessage(QString from, QString id, QString text, QString reply);
    void historyChanged(QVariantMap summary);
    void result(QString id, bool accepted, QString reason);
    void delivered(QString id);
    void read(QString id);
    void updated();
private:
    void frame(const Message &message);
    void stop(const QString &reason,bool transient=false);
    void stock(const QJsonObject &fields);
    void publishKey();
    QDeadlineTimer refresh, timeout;
    QByteArray material;
    QString uploadId, serverVersion;
    int uploads=0, inventory=-1;
    qint64 signedAt=0, epoch=0;
    bool write(QString type, QJsonObject fields);
    bool writePeer(QString type,const QString &account,QJsonObject fields);
    bool flushHistory();
    void statuses();
    void confirmed(const QString &id,const QString &state);
    bool terminal(const QString &account,const QString &id,const QString &reason);
    void transmit(const QString &account, const QString &id, const QString &body,const QString &reply);
    void groupFrame(const Message &message);
    bool groupRequest(const QString &type,QJsonObject fields);
    void nextGroup();
    bool groupPin(const GroupMember &member);
    void publishGroups();
    bool flushGroups();
    void groupReads();
    void groupIncoming(const Message &message,bool buffer);
    bool groupTransfer(const QJsonObject &row,bool retry);
    void groupResume();
    bool groupWrite(const QString &type,const GroupMember &target,const QString &id,const Device::Group &group,
                    QJsonObject fields={});
    void groupTerminal(const QString &id,const QString &code);
    CryptoEngine::Endpoint endpoint(const QString &account) const;
    Device device;
    const QString historyPath;
    const QString groupsPath;
    std::unique_ptr<History> history;
    std::unique_ptr<GroupBook> groups;
    GroupMember groupLocal;
    struct GroupRequest {
        QString id,type,room;
        qint64 after=0,upto=0;
        QDeadlineTimer deadline;
        QJsonArray events;
    };
    GroupRequest groupQuery;
    QStringList groupQueue;
    QSet<QString> groupBlocked;
    struct Intent { QString room,action,target,name,avatar; };
    std::optional<Intent> groupIntent;
    QString createdRoom;
    QStringList invitations;
    QDeadlineTimer inviteDelay;
    struct Flight {
        Device::Group group;
        QString peer,type,original;
        QDeadlineTimer deadline;
        QByteArray cipher;
    };
    QMap<QString,Flight> flights;
    QSet<QString> attempted;
    QList<Message> groupHeld;
    QDeadlineTimer groupPoll;
    QSslSocket socket;
    QTimer timer;
    QTimer reconnect;
    QDeadlineTimer lookup;
    Protocol protocol;
    QJsonObject profile, credentials;
    QMap<QString,QJsonObject> people;
    QSet<QString> conflicts;
    struct Draft { QString peer, body, reply; QDeadlineTimer deadline; quint64 position; };
    quint64 sequence = 0;
    QMap<QString,Draft> drafts;
    QMap<QString,QDeadlineTimer> pending;
    QMap<QString,QString> requests;
    QMap<QString,QList<Message>> held;
    QMap<QString, QPair<QString,QString>> receipts;
    QSet<QString> resumed;
    QSet<QString> acknowledged;
    QString host, ca, loginName;
    QByteArray ticket;
    quint16 port=0;
    int attempts=0;
    bool closing=false;
    bool waiting=false;
    bool switching=false;
    bool reliable = false;
    bool accountSession = false;
    bool queueStatus = false;
    bool recoveryStock = false;
    bool groupListed = false;
    QString blobId,blobRequestId;
    QDeadlineTimer blobDeadline;
    bool blobsReady = false;
    struct Files;
    void cleanupFiles();
    std::shared_ptr<Files> files;
    int phase = 0;
};
