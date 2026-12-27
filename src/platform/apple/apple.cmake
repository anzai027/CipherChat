find_package(Qt6 6.12.1 EXACT REQUIRED COMPONENTS CorePrivate NetworkPrivate Sql Concurrent)
enable_language(OBJCXX)
enable_language(Swift)
set(CMAKE_Swift_LANGUAGE_VERSION 5)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
set(platform "${PROJECT_SOURCE_DIR}/src/platform/apple")
set(crypto "${PROJECT_SOURCE_DIR}/src/crypto")
set(mobile "${PROJECT_SOURCE_DIR}/src/mobile")
set(deps "${PROJECT_SOURCE_DIR}/build/apple/native/${APPLE_SDK}")
set(tls "${PROJECT_SOURCE_DIR}/build/apple/qtbase-everywhere-src-6.12.1/src/plugins/tls")
string(TOLOWER "${CMAKE_OSX_SYSROOT}" sysroot)
if(NOT APPLE_SDK MATCHES "^(iphoneos|iphonesimulator)$" OR NOT sysroot MATCHES "${APPLE_SDK}")
    message(FATAL_ERROR "Specify matching Apple SDK and dependency slice")
endif()
find_package(ZXing 2.3.0 EXACT CONFIG REQUIRED PATHS "${deps}/lib/cmake/ZXing" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)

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
set(QT_NO_SET_XCODE_DEVELOPMENT_TEAM_ID ON)
set(QT_NO_SET_XCODE_CODE_SIGN_STYLE ON)
set(QT_NO_SET_DEFAULT_IOS_LAUNCH_SCREEN ON)
set(QT_NO_SET_XCODE_BUNDLE_IDENTIFIER ON)
set(assets "${PROJECT_SOURCE_DIR}/build/apple/Assets.xcassets")
set(native "${PROJECT_SOURCE_DIR}/src/native")
list(REMOVE_ITEM client_panel wallpaper.cpp)
file(GLOB screens CONFIGURE_DEPENDS "${platform}/*.swift")
# Swift 目标不继承 Qt 的 C++ 编译选项。
add_library(chatcore STATIC
    ${platform}/Core.mm ${platform}/Raster.mm
    ${native}/bridge.cpp ${native}/bridge.h ${native}/raster.h
    ${client_core} ${client_panel} protocol.cpp rows.cpp
    ${crypto}/engine.cpp ${crypto}/device.cpp ${crypto}/context.cpp ${crypto}/attachment.cpp
    ${platform}/vault.mm ${platform}/system.mm ${platform}/picker.mm
    ${mobile}/paths.cpp ${mobile}/session.cpp ${mobile}/phone.cpp ${mobile}/phone.h)
set_source_files_properties("${assets}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
target_compile_definitions(chatcore PRIVATE CIPHERCHAT_NATIVE CIPHERCHAT_VERSION="${PROJECT_VERSION}")
set_target_properties(chatcore PROPERTIES XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES)
target_include_directories(chatcore PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${crypto}" "${native}" "${mobile}" "${platform}" "${deps}/include")
target_link_libraries(chatcore PRIVATE Qt6::Core Qt6::Network Qt6::Sql Qt6::Concurrent
    apple_tls "${deps}/lib/libcipherchat_crypto.a" "${deps}/lib/libsodium.a" ZXing::ZXing
    "-framework ImageIO" "-framework CoreGraphics" "-framework SwiftUI" "-framework UIKit" "-framework LocalAuthentication" "-framework PhotosUI"
    "-framework Network" "-framework UniformTypeIdentifiers" "-framework Security" "-framework SystemConfiguration")
target_link_libraries(chatcore PRIVATE Qt6::QSQLiteDriverPlugin)
add_executable(cipherchat MACOSX_BUNDLE ${screens} "${assets}")
target_link_libraries(cipherchat PRIVATE chatcore "-lc++")
set_target_properties(cipherchat PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
set_target_properties(cipherchat PROPERTIES
    OUTPUT_NAME CipherChat
    MACOSX_BUNDLE_INFO_PLIST "${platform}/Info.plist"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.cipherchat.mobile"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.cipherchat.mobile"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_SUPPORTS_MACCATALYST NO
    QT_NO_ENTRYPOINT ON
    XCODE_ATTRIBUTE_SWIFT_VERSION "5.0"
    XCODE_ATTRIBUTE_CLANG_ENABLE_MODULES YES
    XCODE_ATTRIBUTE_SWIFT_OBJC_BRIDGING_HEADER "${platform}/Core.h"
    XCODE_ATTRIBUTE_ALWAYS_EMBED_SWIFT_STANDARD_LIBRARIES NO
    XCODE_ATTRIBUTE_SWIFT_EMIT_LOC_STRINGS NO)
option(CIPHERCHAT_XCODE_PERSONAL "Allow local Xcode signing with the user's Personal Team" OFF)
if(CIPHERCHAT_XCODE_PERSONAL AND (DEFINED ENV{GITHUB_ACTIONS} OR NOT APPLE_SDK STREQUAL "iphoneos"))
    message(FATAL_ERROR "Personal Team signing is only for a local Xcode device project")
endif()
if(APPLE_SDK STREQUAL "iphonesimulator")
    # 让 Xcode 生成模拟器专用的本地签名与钥匙串身份。
    set_target_properties(cipherchat PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED YES
        XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED YES
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "-")
    target_sources(chatcore PRIVATE "${platform}/Lab.cpp" network.h server.cpp accounts.cpp contacts.cpp
        sessions.cpp recovery.cpp secure.cpp directory.cpp spool.cpp groupledger.cpp blobstore.cpp blobroute.cpp)
    target_compile_definitions(chatcore PRIVATE CIPHERCHAT_SIMULATOR CIPHERCHAT_SERVER_ONLY)
elseif(CIPHERCHAT_XCODE_PERSONAL)
    set_target_properties(cipherchat PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED YES
        XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED YES
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
        XCODE_ATTRIBUTE_CURRENT_PROJECT_VERSION "1")
else()
    # 个人侧载交付由使用者在 Windows 端签名。
    set_target_properties(cipherchat PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
        XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED NO
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "")
endif()
