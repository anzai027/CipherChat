cmake_minimum_required(VERSION 3.24)
project(AppleLoopback LANGUAGES CXX)
if(NOT APPLE OR IOS)
    message(FATAL_ERROR "Use the macOS host toolchain")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.12.1 EXACT REQUIRED COMPONENTS Core CorePrivate Network NetworkPrivate Sql)
qt_standard_project_setup(REQUIRES 6.9)
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(deps "${root}/build/apple/macos")
set(tls "${root}/build/apple/qtbase-everywhere-src-6.12.1/src/plugins/tls")
set(platform "${root}/src/platform/apple")
set(network "${root}/src/network")
set(crypto "${root}/src/crypto")
include("${platform}/tls.cmake")
# macOS 套件的 QtNetwork 启用了 DTLS，须同时提供插件实现和基类。
target_sources(apple_tls PRIVATE
    ${tls}/openssl/qdtls_openssl.cpp ${tls}/openssl/qdtls_openssl_p.h
    ${tls}/shared/qdtls_base.cpp ${tls}/shared/qdtls_base_p.h)
add_executable(sandbox main.cpp
    ${crypto}/engine.cpp ${crypto}/context.cpp ${crypto}/attachment.cpp
    ${network}/network.h ${network}/server.cpp ${network}/protocol.cpp
    ${network}/accounts.cpp ${network}/contacts.cpp ${network}/recovery.cpp ${network}/sessions.cpp
    ${network}/secure.cpp ${network}/directory.cpp ${network}/spool.cpp ${network}/groups.cpp
    ${network}/groupledger.cpp ${network}/blobstore.cpp ${network}/blobroute.cpp)
target_include_directories(sandbox PRIVATE "${crypto}" "${network}" "${deps}/include")
file(STRINGS "${root}/CMakeLists.txt" declaration REGEX "^project\\(CipherChat VERSION")
string(REGEX MATCH "[0-9]+[.][0-9]+[.][0-9]+" version "${declaration}")
if(NOT version)
    message(FATAL_ERROR "Missing project version")
endif()
target_compile_definitions(sandbox PRIVATE CIPHERCHAT_SERVER_ONLY CIPHERCHAT_LOOPBACK_TEST CIPHERCHAT_VERSION="${version}")
target_link_libraries(sandbox PRIVATE Qt6::Core Qt6::Network Qt6::Sql apple_tls
    "${deps}/lib/libcipherchat_crypto.a" "${deps}/lib/libsodium.a"
    "-framework Security" "-framework SystemConfiguration" "-framework CoreFoundation")
