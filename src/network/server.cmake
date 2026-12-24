# 只编译正式服务端所需的模块。
find_package(PkgConfig REQUIRED)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium>=1.0.18)
find_program(CARGO cargo REQUIRED)
find_program(PROTOC protoc REQUIRED)
set(bridge "${CMAKE_BINARY_DIR}/cargo/release/libcipherchat_crypto.so")
add_custom_target(signal
    COMMAND "${CMAKE_COMMAND}" -E env "PROTOC=${PROTOC}" "${CARGO}" build
        --manifest-path "${PROJECT_SOURCE_DIR}/src/crypto/rust/Cargo.toml"
        --target-dir "${CMAKE_BINARY_DIR}/cargo" --release --locked
    BYPRODUCTS "${bridge}" VERBATIM)
add_library(crypto SHARED IMPORTED)
set_target_properties(crypto PROPERTIES IMPORTED_LOCATION "${bridge}" IMPORTED_NO_SONAME TRUE)
add_dependencies(crypto signal)
add_executable(chat_server
    src/crypto/engine.cpp src/crypto/context.cpp src/crypto/attachment.cpp
    src/network/network.h src/network/listen.cpp src/network/server.cpp src/network/protocol.cpp
    src/network/accounts.cpp src/network/contacts.cpp src/network/recovery.cpp src/network/sessions.cpp
    src/network/secure.cpp src/network/directory.cpp src/network/spool.cpp src/network/groups.cpp
    src/network/groupledger.cpp src/network/blobstore.cpp src/network/blobroute.cpp)
target_include_directories(chat_server PRIVATE src/crypto src/network)
target_compile_definitions(chat_server PRIVATE CIPHERCHAT_SERVER_ONLY CIPHERCHAT_VERSION="${PROJECT_VERSION}")
target_link_libraries(chat_server PRIVATE crypto Qt6::Network Qt6::Sql PkgConfig::SODIUM)
set_target_properties(chat_server PROPERTIES INSTALL_RPATH "$ORIGIN")
install(TARGETS chat_server RUNTIME DESTINATION bin)
install(FILES "${bridge}" DESTINATION bin)
include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME cipherchat.listener COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/listener.py" "$<TARGET_FILE:chat_server>")
    set_tests_properties(cipherchat.listener PROPERTIES TIMEOUT 45)
endif()
