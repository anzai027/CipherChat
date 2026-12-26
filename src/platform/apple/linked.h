#pragma once
#include <QtCore/qconfig.h>
#include <openssl/opensslv.h>

// 只对独立链接 OpenSSL 的 Qt 插件覆盖 iOS 套件的默认配置。
#if !defined(QT_LINKED_OPENSSL) || OPENSSL_VERSION_NUMBER < 0x30500000L
#error The Apple TLS plugin requires a linked OpenSSL 3.5 or later
#endif
#undef QT_NO_OPENSSL
