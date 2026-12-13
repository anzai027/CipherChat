#pragma once

#include <QByteArray>
#include <memory>
#include <QUuid>

struct Engine;

class CryptoEngine final {
public:
    enum class Role : unsigned char { Alice, Bob };
    enum class Error { Ok, Invalid, Identity, Duplicate, Protocol, Internal };
    struct Result {
        Error error;
        QByteArray data;
        bool ok() const { return error == Error::Ok; }
    };

    explicit CryptoEngine(Role role);
    struct Endpoint { QUuid account; quint8 device; };
    Result select(const Endpoint &local, const Endpoint &remote);
    Result fingerprint();
    Result scan() { return call(16); }
    Result compare(const QByteArray &bytes) { return call(17,bytes); }
    Result session() { return call(13); }
    Result identity();
    Result reset() { return call(14); }
    Result sign(const QByteArray &digest);
    static bool verify(const QByteArray &key, const QByteArray &digest, const QByteArray &signature);
    static bool validBundle(const QByteArray &key, const QByteArray &bundle);
    Result bundle();
    Result issue();
    Result maintain() { return call(15); }
    Result trust(const QByteArray &key);
    Result establish(const QByteArray &bundle);
    Result encrypt(const QByteArray &plain);
    Result decrypt(const QByteArray &cipher);
    Result save();
    Result restore(const QByteArray &snapshot);

private:
    struct Deleter { void operator()(Engine *engine) const noexcept; };
    std::unique_ptr<Engine, Deleter> engine;
    Error status;
    Result call(unsigned op, const QByteArray &input = {});
};
