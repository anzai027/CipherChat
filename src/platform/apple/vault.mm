#include "apple.h"
#include "paths.h"
#include "vault.h"
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <sodium.h>
#import <Foundation/Foundation.h>
#import <Security/Security.h>

namespace {
constexpr auto limit=16*1024*1024;
constexpr auto nonce=crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
constexpr auto overhead=1+nonce+crypto_aead_xchacha20poly1305_ietf_ABYTES;

struct Key {
    unsigned char data[crypto_aead_xchacha20poly1305_ietf_KEYBYTES]{};
    ~Key() { sodium_memzero(data,sizeof data); }

    bool load(bool first=false) {
        @autoreleasepool {
            NSMutableDictionary *query=[@{
                (__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,
                (__bridge id)kSecAttrService:@"org.cipherchat.mobile.vault",
                (__bridge id)kSecAttrAccount:@"storage.v1",
                (__bridge id)kSecAttrSynchronizable:@NO,
                (__bridge id)kSecReturnData:@YES
            } mutableCopy];
            CFTypeRef result=nullptr;
            const auto status=SecItemCopyMatching((__bridge CFDictionaryRef)query,&result);
            NSData *bytes=(NSData *)CFBridgingRelease(result);
            if (status==errSecSuccess && bytes.length==sizeof data) {
                [bytes getBytes:data length:sizeof data];
                return true;
            }
#ifdef CIPHERCHAT_SIMULATOR
            checkpoint("Keychain read "+QByteArray::number(status));
#endif
            if (!first || status!=errSecItemNotFound) return false;
            crypto_aead_xchacha20poly1305_ietf_keygen(data);
            [query removeObjectForKey:(__bridge id)kSecReturnData];
            query[(__bridge id)kSecAttrAccessible]=(__bridge id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly;
            query[(__bridge id)kSecValueData]=[NSData dataWithBytesNoCopy:data length:sizeof data freeWhenDone:NO];
            const auto resultCode=SecItemAdd((__bridge CFDictionaryRef)query,nullptr);
#ifdef CIPHERCHAT_SIMULATOR
            checkpoint("Keychain add "+QByteArray::number(resultCode));
#endif
            return resultCode==errSecSuccess;
        }
    }
};

// iOS 升级后容器路径可能变化，只绑定应用内相对位置。
QByteArray slot(const QString &path) {
    const QDir root(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    const auto name=root.relativeFilePath(path);
    if (!Paths::parents(path) || name.isEmpty() || name.startsWith("../") || QDir::isAbsolutePath(name)) return {};
    return "CipherChat/vault/1/"+name.toUtf8();
}
}

bool Apple::protect(const QString &path) {
    @autoreleasepool {
        NSURL *url=[NSURL fileURLWithPath:path.toNSString()];
        return [[NSFileManager defaultManager] setAttributes:@{NSFileProtectionKey:NSFileProtectionComplete}
            ofItemAtPath:url.path error:nil] && [url setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
    }
}

bool Apple::prepare(const QString &root,bool *existing) {
    if (sodium_init()<0 || !Apple::protect(root)) return false;
    const auto file=root+"/install.vault";
    const bool first=!QFile::exists(file) && !QFile::exists(root+"/profiles") &&
        !QFile::exists(root+"/privacy.vault") && !QFile::exists(root+"/phone.ini") &&
        !QFile::exists(root+"/binding.vault") && !QFile::exists(root+"/trust");
    if (!first && (!QFileInfo::exists(file) || QFileInfo(file).isSymLink() ||
        (QFileInfo::exists(root+"/binding.vault") && !QFileInfo::exists(root+"/phone.ini")))) return false;
    Key key;
    if (!key.load(first)) return false;
    Vault marker(file);
    const QByteArray version="CipherChat/install/1";
    if (first && marker.save(version)!=Vault::Status::Ok) return false;
    QByteArray value;
    if (marker.load(value)!=Vault::Status::Ok || value!=version) return false;
    if (existing) *existing=!first;
    return true;
}

Vault::Vault(const QString &file) : path(file),lock(file+".lock") {
    lock.setStaleLockTime(0);
    lock.tryLock();
}

#ifdef CIPHERCHAT_SIMULATOR
// 仅隔离模拟器的升级用例临时变更测试项名称，原样还原后再校验旧资料。
bool Apple::keycheck(const QString &root) {
    @autoreleasepool {
        if (!qEnvironmentVariable("CIPHERCHAT_CASE").endsWith("-upgrade") ||
            !QFile::exists(root+"/checks/history.sqlite") || !QFile::exists(root+"/install.vault")) return false;
        auto query=[](NSString *account) {
            return @{
                (__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,
                (__bridge id)kSecAttrService:@"org.cipherchat.mobile.vault",
                (__bridge id)kSecAttrAccount:account,
                (__bridge id)kSecAttrSynchronizable:@NO
            };
        };
        auto rename=[&](NSString *from,NSString *to) {
            NSDictionary *fields=@{(__bridge id)kSecAttrAccount:to};
            return SecItemUpdate((__bridge CFDictionaryRef)query(from),(__bridge CFDictionaryRef)fields)==errSecSuccess;
        };
        NSString *name=@"storage.v1";
        NSString *isolated=NSUUID.UUID.UUIDString;
        NSMutableDictionary *attributes=[query(name) mutableCopy];
        attributes[(__bridge id)kSecReturnAttributes]=@YES;
        CFTypeRef ref=nullptr;
        const auto status=SecItemCopyMatching((__bridge CFDictionaryRef)attributes,&ref);
        NSDictionary *info=(NSDictionary *)CFBridgingRelease(ref);
        if (status!=errSecSuccess || ![info[(__bridge id)kSecAttrAccessible]
            isEqual:(__bridge id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly]) return false;
        if (!rename(name,isolated)) return false;
        const bool refused=!Apple::prepare(root);
        const bool missing=SecItemCopyMatching((__bridge CFDictionaryRef)query(name),nullptr)==errSecItemNotFound;
        const bool restored=rename(isolated,name);
        return refused && missing && restored && Apple::prepare(root);
    }
}
#endif

Vault::Status Vault::load(QByteArray &plain) const {
    plain.clear();
    if (!lock.isLocked()) return Status::Locked;
    const auto name=slot(path);
    Key key;
    if (name.isEmpty() || !key.load()) return Status::Io;
    QFile file(path);
    if (!file.exists()) return Status::Missing;
    if (!Paths::local(path,false) || !file.open(QIODevice::ReadOnly)) return Status::Io;
    const auto size=file.size();
    if (size<=overhead || size>limit+overhead) return Status::Invalid;
    const auto data=file.read(size+1);
    if (file.error()!=QFileDevice::NoError || data.size()!=size) return Status::Io;
    const auto *bytes=reinterpret_cast<const unsigned char *>(data.constData());
    if (bytes[0]!=1) return Status::Invalid;
    QByteArray value(size-overhead,Qt::Uninitialized);
    if (crypto_aead_xchacha20poly1305_ietf_decrypt(reinterpret_cast<unsigned char *>(value.data()),nullptr,nullptr,
        bytes+1+nonce,size-1-nonce,reinterpret_cast<const unsigned char *>(name.constData()),name.size(),
        bytes+1,key.data)!=0) return Status::Invalid;
    plain.swap(value);
    return Status::Ok;
}

Vault::Status Vault::save(const QByteArray &plain) const {
    if (!lock.isLocked()) return Status::Locked;
    if (plain.isEmpty() || plain.size()>limit) return Status::Invalid;
    const auto name=slot(path);
    Key key;
    if (name.isEmpty() || !key.load()) return Status::Io;
    QByteArray data(plain.size()+overhead,Qt::Uninitialized);
    auto *bytes=reinterpret_cast<unsigned char *>(data.data());
    bytes[0]=1;
    randombytes_buf(bytes+1,nonce);
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(bytes+1+nonce,nullptr,
        reinterpret_cast<const unsigned char *>(plain.constData()),plain.size(),
        reinterpret_cast<const unsigned char *>(name.constData()),name.size(),nullptr,bytes+1,key.data)!=0)
        return Status::Io;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner) ||
        file.write(data)!=data.size() || !file.commit() || !Apple::protect(path)) return Status::Io;
    return Status::Ok;
}
