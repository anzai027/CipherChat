#pragma once
#include <QByteArray>
#include <QLockFile>

class Vault final {
public:
    enum class Status { Ok, Missing, Locked, Invalid, Io };
    explicit Vault(const QString &path);
    Status load(QByteArray &plain) const;
    Status save(const QByteArray &plain) const;
private:
    QString path;
    QLockFile lock;
};
