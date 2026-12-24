if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "CipherChat crypto requires x64 MSVC")
endif()
find_program(CARGO cargo HINTS "$ENV{USERPROFILE}/.cargo/bin" REQUIRED)
find_program(PROTOC protoc REQUIRED)
set(toolchain "+1.98.1-x86_64-pc-windows-msvc")
set(manifest "${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.toml")
set(cache "${CMAKE_BINARY_DIR}/cargo")
set(profile "${cache}/x86_64-pc-windows-msvc/release")
set(options --manifest-path "${manifest}" --target-dir "${cache}" --target x86_64-pc-windows-msvc --release --locked)
set(cargo_cmd "${CMAKE_COMMAND}" -E env "PROTOC=${PROTOC}" "${CARGO}" "${toolchain}")
add_custom_target(cipherchat_bridge
    COMMAND ${cargo_cmd} build ${options}
    BYPRODUCTS "${profile}/cipherchat_crypto.dll.lib" "${profile}/cipherchat_crypto.dll"
    VERBATIM)
add_custom_target(cipherchat_runtime
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${profile}/cipherchat_crypto.dll" "${CMAKE_BINARY_DIR}/cipherchat_crypto.dll"
    DEPENDS cipherchat_bridge
    VERBATIM)
add_library(cipherchat_crypto STATIC engine.cpp vault.cpp device.cpp context.cpp)
target_link_libraries(cipherchat_crypto PUBLIC Qt6::Core PRIVATE Crypt32 "${profile}/cipherchat_crypto.dll.lib")
target_include_directories(cipherchat_crypto PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
add_dependencies(cipherchat_crypto cipherchat_bridge)

if(BUILD_TESTING)
    qt_add_executable(crypto_test ../../tests/crypto.cpp)
    target_link_libraries(crypto_test PRIVATE cipherchat_crypto Qt6::Test)
    qt_add_executable(storage_test ../../tests/storage.cpp)
    target_link_libraries(storage_test PRIVATE cipherchat_crypto Qt6::Test)
    add_test(NAME cipherchat.storage COMMAND storage_test)
    add_test(NAME cipherchat.crypto COMMAND crypto_test)
    set_tests_properties(cipherchat.crypto cipherchat.storage PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${profile};PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    add_test(NAME cipherchat.ffi COMMAND ${cargo_cmd} test ${options} --lib)
endif()
