#include "vault.h"
#include "timing.h"
#include <QFile>
#include <QSaveFile>
#include <windows.h>
#include <wincrypt.h>

namespace {
constexpr int limit = 16 * 1024 * 1024;

struct Buffer {
    DATA_BLOB blob{};
    ~Buffer() {
        if (blob.pbData) {
            SecureZeroMemory(blob.pbData, blob.cbData);
            LocalFree(blob.pbData);
        }
    }
};

DATA_BLOB borrow(const QByteArray &bytes) {
    return {DWORD(bytes.size()), reinterpret_cast<BYTE *>(const_cast<char *>(bytes.constData()))};
}
}

Vault::Vault(const QString &file) : path(file), lock(file + ".lock") {
    lock.setStaleLockTime(0);
    lock.tryLock();
}

Vault::Status Vault::load(QByteArray &plain) const {
    plain.clear();
    if (!lock.isLocked()) return Status::Locked;
    QFile file(path);
    if (!file.exists()) return Status::Missing;
    if (!file.open(QIODevice::ReadOnly)) return Status::Io;
    if (file.size() <= 0 || file.size() > limit + 65536) return Status::Invalid;
    const QByteArray bytes = file.read(file.size());
    if (file.error() != QFileDevice::NoError || bytes.size() != file.size()) return Status::Io;
    auto input = borrow(bytes);
    Buffer output;
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &output.blob)) return Status::Invalid;
    if (!output.blob.cbData || output.blob.cbData > limit) return Status::Invalid;
    plain = QByteArray(reinterpret_cast<const char *>(output.blob.pbData), output.blob.cbData);
    return Status::Ok;
}

Vault::Status Vault::save(const QByteArray &plain) const {
    if (!lock.isLocked()) return Status::Locked;
    if (plain.isEmpty() || plain.size() > limit) return Status::Invalid;
    auto input = borrow(plain);
    Buffer output;
    {
        const timing::Scope measure(timing::Step::Protect);
        if (!CryptProtectData(&input, L"CipherChat", nullptr, nullptr, nullptr,
                              CRYPTPROTECT_UI_FORBIDDEN, &output.blob)) return Status::Io;
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(reinterpret_cast<const char *>(output.blob.pbData), output.blob.cbData)
            != output.blob.cbData || !file.commit()) return Status::Io;
    return Status::Ok;
}
