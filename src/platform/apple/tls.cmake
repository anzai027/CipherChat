# 从同一版 Qt 构建静态 TLS 插件，保持 TLS 1.3。
add_library(apple_tls STATIC
    ${tls}/shared/qx509_base.cpp ${tls}/shared/qtlskey_base.cpp ${tls}/shared/qasn1element.cpp
    ${tls}/shared/qsslsocket_mac_shared.cpp
    ${tls}/openssl/qtlsbackend_openssl.cpp ${tls}/openssl/qtlsbackend_openssl_p.h
    ${tls}/openssl/qx509_openssl.cpp ${tls}/openssl/qtlskey_openssl.cpp
    ${tls}/openssl/qtls_openssl.cpp ${tls}/openssl/qssldiffiehellmanparameters_openssl.cpp
    ${tls}/openssl/qsslcontext_openssl.cpp ${tls}/openssl/qsslsocket_openssl_symbols.cpp)
target_link_libraries(apple_tls PRIVATE Qt6::NetworkPrivate Qt6::CorePrivate
    "${deps}/lib/libssl.a" "${deps}/lib/libcrypto.a" "-framework Security" "-framework CoreFoundation")
target_include_directories(apple_tls PRIVATE "${deps}/include")
target_compile_options(apple_tls PRIVATE "-include" "${platform}/linked.h")
target_compile_definitions(apple_tls PRIVATE QT_STATICPLUGIN QT_LINKED_OPENSSL OPENSSL_API_COMPAT=0x10100000L QT_NO_CAST_FROM_ASCII)
