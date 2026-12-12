#include "engine.h"
#include "timing.h"
#include <cstddef>
#include <cstdint>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

struct Buffer { std::uint8_t *data; std::size_t size; };
extern "C" {
int cc_verify(const void *key, const void *digest, const void *signature);
int cc_validate_bundle(const void *key, const void *data, size_t size);
int cc_create(std::uint8_t role, Engine **engine);
int cc_call(Engine *engine, std::uint32_t op, const std::uint8_t *input, std::size_t size, Buffer *out);
void cc_destroy(Engine *engine);
void cc_release(Buffer *out);
std::uint64_t cc_timing(std::size_t index,std::uint64_t *nanos);
}

namespace {
struct RustTotals {
    ~RustTotals() {
        for (std::size_t i=0; i<2; ++i) {
            std::uint64_t nanos{};
            const auto calls=cc_timing(i,&nanos);
            if (calls) std::fprintf(stderr,"cipherchat-timing %s %llu %llu\n",i ? "signal_decrypt" : "signal_encrypt",
                                    static_cast<unsigned long long>(calls),static_cast<unsigned long long>(nanos));
        }
    }
};
}

void CryptoEngine::Deleter::operator()(Engine *value) const noexcept { cc_destroy(value); }

CryptoEngine::CryptoEngine(Role role) {
    Engine *value = nullptr;
    status = static_cast<Error>(cc_create(static_cast<std::uint8_t>(role), &value));
    engine.reset(value);
}

CryptoEngine::Result CryptoEngine::call(unsigned op, const QByteArray &input) {
    if (!engine) return {status == Error::Ok ? Error::Invalid : status, {}};
    Buffer out{};
    auto guard = std::unique_ptr<Buffer, decltype(&cc_release)>(&out, cc_release);
    auto bytes = reinterpret_cast<const std::uint8_t *>(input.constData());
    if (timing::enabled()) { static RustTotals totals; }
    const auto code=[&] {
        const timing::Scope measure(timing::Step::Ffi);
        return cc_call(engine.get(),op,bytes,input.size(),&out);
    }();
    const auto error=static_cast<Error>(code);
    if (error != Error::Ok || !out.size) return {error, {}};
    return {error, QByteArray(reinterpret_cast<const char *>(out.data), static_cast<qsizetype>(out.size))};
}

CryptoEngine::Result CryptoEngine::identity() { return call(1); }
CryptoEngine::Result CryptoEngine::bundle() { return call(2); }
CryptoEngine::Result CryptoEngine::trust(const QByteArray &key) { return call(3, key); }
CryptoEngine::Result CryptoEngine::establish(const QByteArray &bundle) { return call(4, bundle); }
CryptoEngine::Result CryptoEngine::encrypt(const QByteArray &plain) {
    const timing::Scope measure(timing::Step::Encrypt);
    return call(5, plain);
}
CryptoEngine::Result CryptoEngine::decrypt(const QByteArray &cipher) {
    const timing::Scope measure(timing::Step::Decrypt);
    return call(6, cipher);
}
CryptoEngine::Result CryptoEngine::save() { return call(7); }
CryptoEngine::Result CryptoEngine::restore(const QByteArray &snapshot) { return call(8, snapshot); }

CryptoEngine::Result CryptoEngine::select(const Endpoint &local, const Endpoint &remote) {
    if (local.account.isNull() || remote.account.isNull()) return {Error::Invalid, {}};
    auto encode = [](const Endpoint &endpoint) {
        return QJsonObject{{"account", endpoint.account.toString(QUuid::WithoutBraces)},
                           {"device", endpoint.device}};
    };
    return call(9, QJsonDocument(QJsonArray{encode(local), encode(remote)}).toJson(QJsonDocument::Compact));
}

CryptoEngine::Result CryptoEngine::fingerprint() { return call(10); }

CryptoEngine::Result CryptoEngine::issue() { return call(11); }

CryptoEngine::Result CryptoEngine::sign(const QByteArray &digest) { return call(12, digest); }

bool CryptoEngine::verify(const QByteArray &key, const QByteArray &digest, const QByteArray &signature) {
    return key.size() == 33 && digest.size() == 32 && signature.size() == 64 &&
           cc_verify(key.constData(), digest.constData(), signature.constData()) == 0;
}
bool CryptoEngine::validBundle(const QByteArray &key, const QByteArray &bundle) {
    return key.size() == 33 && cc_validate_bundle(key.constData(), bundle.constData(), size_t(bundle.size())) == 0;
}
