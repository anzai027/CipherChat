add_library(cipherchat_network STATIC network.h protocol.cpp client.cpp server.cpp)
target_link_libraries(cipherchat_network PUBLIC Qt6::Network)
target_include_directories(cipherchat_network PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
qt_add_executable(chat_server listen.cpp)
set_target_properties(chat_server PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(chat_server PRIVATE cipherchat_network)
add_library(cipherchat_desktop STATIC desktop.cpp desktop.h)
target_link_libraries(cipherchat_desktop PUBLIC cipherchat_network Qt6::Quick)
qt_add_executable(chat_client window.cpp)
if(WIN32)
    foreach(target IN ITEMS cipherchat chat_client)
        target_sources(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/brand.rc")
        target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(${target} PRIVATE shell32)
    endforeach()
endif()
foreach(app IN ITEMS cipherchat chat_client)
    target_link_libraries(${app} PRIVATE cipherchat_desktop)
endforeach()
set(desktop_views
    Chat.qml Theme.qml Brand.qml Landscape.qml Press.qml Entry.qml Selector.qml Toggle.qml Preferences.qml
    Bubble.qml Glyph.qml Avatar.qml GroupAvatar.qml MessageStatus.qml Tool.qml
    brand.png brand.ico)
foreach(app IN ITEMS cipherchat chat_client)
    qt_add_resources(${app} chat PREFIX "/" FILES ${desktop_views})
endforeach()
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    qt_add_executable(network_test ../../tests/network.cpp)
    set_target_properties(network_test PROPERTIES WIN32_EXECUTABLE FALSE)
    add_dependencies(network_test chat_server chat_client)
    target_link_libraries(network_test PRIVATE cipherchat_network Qt6::Test)
    add_test(NAME cipherchat.network COMMAND network_test)
    set_tests_properties(cipherchat.network PROPERTIES TIMEOUT 90
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()


if(BUILD_TESTING)
    qt_add_executable(desktop_test ../../tests/desktop.cpp)
    set_target_properties(desktop_test PROPERTIES WIN32_EXECUTABLE FALSE)
    qt_add_resources(desktop_test views PREFIX "/" FILES ${desktop_views})
    target_link_libraries(desktop_test PRIVATE cipherchat_desktop Qt6::Test)
    add_test(NAME cipherchat.desktop COMMAND desktop_test -o "${CMAKE_BINARY_DIR}/desktop-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.desktop PROPERTIES TIMEOUT 60
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE};QT_QUICK_BACKEND=software"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()

if(CIPHERCHAT_CRYPTO)
    find_package(Qt6 REQUIRED COMPONENTS Sql)
    set(CIPHERCHAT_SODIUM_ROOT "${PROJECT_SOURCE_DIR}/build/libsodium-1.0.22/libsodium"
        CACHE PATH "Official libsodium 1.0.22 Windows MSVC SDK")
    set(sodium_dir "${CIPHERCHAT_SODIUM_ROOT}/x64/Release/v143/dynamic")
    if(NOT EXISTS "${sodium_dir}/libsodium.dll" OR NOT EXISTS "${sodium_dir}/libsodium.lib"
       OR NOT EXISTS "${CIPHERCHAT_SODIUM_ROOT}/include/sodium.h")
        message(FATAL_ERROR "Set CIPHERCHAT_SODIUM_ROOT to the verified libsodium 1.0.22 MSVC archive's libsodium directory")
    endif()
    add_library(cipherchat_sodium SHARED IMPORTED)
    set_target_properties(cipherchat_sodium PROPERTIES
        IMPORTED_LOCATION "${sodium_dir}/libsodium.dll"
        IMPORTED_IMPLIB "${sodium_dir}/libsodium.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${CIPHERCHAT_SODIUM_ROOT}/include")
    add_custom_target(cipherchat_sodium_runtime
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sodium_dir}/libsodium.dll" "${CMAKE_BINARY_DIR}/libsodium.dll"
        VERBATIM)
    add_library(cipherchat_attachments STATIC ../crypto/attachment.cpp)
    target_include_directories(cipherchat_attachments PUBLIC "${PROJECT_SOURCE_DIR}/src/crypto")
    target_link_libraries(cipherchat_attachments PUBLIC Qt6::Core PRIVATE cipherchat_sodium)
    add_dependencies(cipherchat_attachments cipherchat_sodium_runtime)
    if(BUILD_TESTING)
        qt_add_executable(attachments_test ../../tests/attachments.cpp)
        set_target_properties(attachments_test PROPERTIES WIN32_EXECUTABLE FALSE)
        target_link_libraries(attachments_test PRIVATE cipherchat_attachments cipherchat_sodium Qt6::Test)
        add_test(NAME cipherchat.attachments_format COMMAND attachments_test)
        set_tests_properties(cipherchat.attachments_format PROPERTIES TIMEOUT 90 ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endif()
    add_library(cipherchat_accounts STATIC accounts.cpp contacts.cpp sessions.cpp recovery.cpp)
    target_include_directories(cipherchat_accounts PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(cipherchat_accounts PUBLIC Qt6::Core Qt6::Sql cipherchat_sodium)
    add_dependencies(cipherchat_accounts cipherchat_sodium_runtime)
    add_library(cipherchat_directory STATIC directory.cpp)
    target_include_directories(cipherchat_directory PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(cipherchat_directory PUBLIC Qt6::Sql PRIVATE cipherchat_crypto)
    target_link_libraries(cipherchat_accounts PRIVATE cipherchat_directory)
    find_package(ZXing 2.3.0 EXACT CONFIG REQUIRED HINTS "$ENV{CIPHERCHAT_DEPS}/qr-sdk" "${PROJECT_SOURCE_DIR}/build/qr-sdk")
    add_library(cipherchat_secure STATIC qr.cpp secure.cpp messenger.cpp messenger.h spool.cpp history.cpp groups.cpp groupbook.cpp groupledger.cpp blobstore.cpp blobroute.cpp blobtransfer.cpp filejobs.cpp)
    target_compile_definitions(cipherchat_secure PRIVATE CIPHERCHAT_VERSION="${PROJECT_VERSION}")
    target_link_libraries(cipherchat_secure PUBLIC cipherchat_directory cipherchat_network cipherchat_crypto cipherchat_accounts PRIVATE cipherchat_attachments Qt6::Gui ZXing::ZXing)
    if(BUILD_TESTING)
        qt_add_executable(accounts_test ../../tests/accounts.cpp)
        target_link_libraries(accounts_test PRIVATE cipherchat_accounts Qt6::Test)
        add_test(NAME cipherchat.accounts COMMAND accounts_test)
        set_tests_properties(cipherchat.accounts PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
        qt_add_executable(directory_test ../../tests/directory.cpp)
        target_link_libraries(directory_test PRIVATE cipherchat_directory cipherchat_crypto Qt6::Test)
        add_test(NAME cipherchat.directory COMMAND directory_test)
        qt_add_executable(privacy_test ../../tests/privacy.cpp)
        set_target_properties(privacy_test PROPERTIES WIN32_EXECUTABLE FALSE)
        target_link_libraries(privacy_test PRIVATE cipherchat_panel Qt6::Test Qt6::Gui)
        add_test(NAME cipherchat.privacy COMMAND privacy_test)
        set_tests_properties(cipherchat.directory cipherchat.privacy PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endif()
endif()

if(BUILD_TESTING AND CIPHERCHAT_CRYPTO)
    qt_add_executable(history_test ../../tests/history.cpp)
    target_link_libraries(history_test PRIVATE cipherchat_secure Qt6::Test)
    add_test(NAME cipherchat.history COMMAND history_test)
    set_tests_properties(cipherchat.history PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    qt_add_executable(offline_test ../../tests/offline.cpp)
    target_link_libraries(offline_test PRIVATE cipherchat_secure Qt6::Test)
    add_test(NAME cipherchat.offline COMMAND offline_test ledger restart recovery)
    add_test(NAME cipherchat.device_recovery COMMAND offline_test recoveryBarriers recoveryClaims
             -o "${CMAKE_BINARY_DIR}/device-recovery-results.txt,txt" -o -,txt)
    add_test(NAME cipherchat.profile_workload COMMAND offline_test traffic)
    add_test(NAME cipherchat.expiry COMMAND offline_test expiry)
    set_tests_properties(cipherchat.offline cipherchat.device_recovery cipherchat.profile_workload cipherchat.expiry PROPERTIES TIMEOUT 180
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    set_property(TEST cipherchat.profile_workload APPEND PROPERTY ENVIRONMENT "CIPHERCHAT_TIMING=1")
    qt_add_executable(auth_test ../../tests/auth.cpp)
    target_link_libraries(auth_test PRIVATE cipherchat_secure Qt6::Test)
    set_target_properties(auth_test PROPERTIES WIN32_EXECUTABLE FALSE)
    add_test(NAME cipherchat.auth COMMAND auth_test -o "${CMAKE_BINARY_DIR}/auth-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.auth PROPERTIES TIMEOUT 90
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    qt_add_executable(sealed_test ../../tests/sealed.cpp)
    target_link_libraries(sealed_test PRIVATE cipherchat_secure Qt6::Test)
    set_target_properties(sealed_test PROPERTIES WIN32_EXECUTABLE FALSE)
    add_test(NAME cipherchat.sealed COMMAND sealed_test -o "${CMAKE_BINARY_DIR}/sealed-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.sealed PROPERTIES TIMEOUT 90
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()

if(NOT CIPHERCHAT_CRYPTO)
    message(FATAL_ERROR "The desktop and server require the Signal cryptography module")
endif()
add_library(cipherchat_panel STATIC panel.cpp panel.h notice.cpp notice.h guard.cpp guard.h art.cpp art.h wallpaper.cpp previews.cpp previews.h)
target_link_libraries(cipherchat_panel PRIVATE cipherchat_sodium Wtsapi32)
target_link_libraries(cipherchat_panel PUBLIC cipherchat_secure cipherchat_desktop PRIVATE cipherchat_attachments)
set(CIPHERCHAT_CA "" CACHE FILEPATH "Approved public CA PEM for desktop clients")
set(CIPHERCHAT_AZURE "" CACHE FILEPATH "Private text file containing the deployment IPv4 address")
if(CIPHERCHAT_AZURE AND NOT CIPHERCHAT_CA)
    message(FATAL_ERROR "The Azure preset requires an approved public CA")
endif()
if(CIPHERCHAT_CA)
    find_program(CA_OPENSSL openssl REQUIRED)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CIPHERCHAT_CA}")
    set(public "${CMAKE_CURRENT_BINARY_DIR}/trust/ca.pem")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/trust")
    file(READ "${CIPHERCHAT_CA}" input)
    if(input MATCHES "PRIVATE KEY")
        message(FATAL_ERROR "Provide only the public CA certificate")
    endif()
    execute_process(COMMAND "${CA_OPENSSL}" x509 -in "${CIPHERCHAT_CA}" -outform PEM -out "${public}"
                    COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CA_OPENSSL}" x509 -in "${public}" -noout -ext basicConstraints
                    OUTPUT_VARIABLE constraints COMMAND_ERROR_IS_FATAL ANY)
    if(NOT constraints MATCHES "CA:TRUE")
        message(FATAL_ERROR "Expected CA:TRUE")
    endif()
    file(READ "${public}" canonical)
    string(STRIP "${canonical}" canonical)
    string(STRIP "${input}" input)
    if(NOT input STREQUAL canonical)
        message(FATAL_ERROR "Expected a single canonical public PEM certificate")
    endif()
    set(trust "${public}")
    if(CIPHERCHAT_AZURE)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CIPHERCHAT_AZURE}")
        file(READ "${CIPHERCHAT_AZURE}" endpoint)
        string(STRIP "${endpoint}" endpoint)
        if(NOT endpoint MATCHES "^[0-9]+[.][0-9]+[.][0-9]+[.][0-9]+$")
            message(FATAL_ERROR "Expected a single deployment IPv4 address")
        endif()
        set(preset "${CMAKE_CURRENT_BINARY_DIR}/trust/azure.txt")
        file(WRITE "${preset}" "${endpoint}")
        list(APPEND trust "${preset}")
    endif()
endif()
foreach(app IN ITEMS cipherchat chat_client)
    if(CIPHERCHAT_CA)
        qt_add_resources(${app} deployment PREFIX "/" BASE "${CMAKE_CURRENT_BINARY_DIR}" FILES ${trust})
    endif()
    target_link_libraries(${app} PRIVATE cipherchat_panel)
    qt_add_resources(${app} lockscreen PREFIX "/" FILES Lock.qml)
endforeach()
target_link_libraries(chat_server PRIVATE cipherchat_secure)
foreach(app IN ITEMS cipherchat chat_client chat_server)
    add_dependencies(${app} cipherchat_runtime)
endforeach()
if(BUILD_TESTING)
    qt_add_executable(remote_test EXCLUDE_FROM_ALL ../../tests/remote.cpp)
    set_target_properties(remote_test PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(remote_test PRIVATE cipherchat_panel Qt6::Test)
    add_dependencies(remote_test cipherchat_runtime)
    qt_add_resources(remote_test views PREFIX "/" FILES Lock.qml ${desktop_views})
    if(CIPHERCHAT_CA)
        qt_add_resources(remote_test deployment PREFIX "/" BASE "${CMAKE_CURRENT_BINARY_DIR}" FILES ${trust})
    endif()
    qt_add_executable(tls_test_server listen.cpp)
    qt_add_executable(tls_test_client window.cpp)
    qt_add_resources(tls_test_client baseline PREFIX "/" FILES ${desktop_views})
    foreach(app IN ITEMS tls_test_server tls_test_client)
        target_compile_definitions(${app} PRIVATE CIPHERCHAT_LEGACY_TEST)
        set_target_properties(${app} PROPERTIES WIN32_EXECUTABLE FALSE)
    endforeach()
    target_link_libraries(tls_test_server PRIVATE cipherchat_network)
    target_link_libraries(tls_test_client PRIVATE cipherchat_desktop)
    add_dependencies(network_test tls_test_server tls_test_client)
endif()

if(BUILD_TESTING AND CIPHERCHAT_CRYPTO)
    qt_add_executable(account_load ../../tests/accountload.cpp)
    set_target_properties(account_load PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(account_load PRIVATE cipherchat_secure Qt6::Test Psapi)
    add_dependencies(account_load chat_server cipherchat_runtime)
    qt_add_executable(message_bench ../../tests/benchmark.cpp)
    set_target_properties(message_bench PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(message_bench PRIVATE cipherchat_secure)
    qt_add_executable(signal_test_server listen.cpp)
    set_target_properties(signal_test_server PROPERTIES WIN32_EXECUTABLE FALSE)
    target_compile_definitions(signal_test_server PRIVATE CIPHERCHAT_SIGNAL_TEST)
    target_link_libraries(signal_test_server PRIVATE cipherchat_secure)
    add_dependencies(signal_test_server cipherchat_runtime)
endif()

if(BUILD_TESTING AND CIPHERCHAT_CRYPTO)
    qt_add_executable(visual_test ../../tests/visual.cpp)
    set_target_properties(visual_test PROPERTIES WIN32_EXECUTABLE FALSE)
    qt_add_resources(visual_test scenes PREFIX "/" FILES Lock.qml ${desktop_views})
    target_link_libraries(visual_test PRIVATE cipherchat_panel Qt6::Test)
    add_test(NAME cipherchat.visual COMMAND visual_test art previews contrast scenes layout navigation menus receipts alerts paging
        matrix:800x600 cycles alignment catalogue -o "${CMAKE_BINARY_DIR}/visual-results.txt,txt" -o -,txt)
    add_test(NAME cipherchat.ui_exit COMMAND visual_test interrupts privacy lockExit caret
        -o "${CMAKE_BINARY_DIR}/ui_exit-results.txt,txt" -o -,txt)
    add_test(NAME cipherchat.ui_files COMMAND visual_test attachments mosaics options downloads elsewhere
        -o "${CMAKE_BINARY_DIR}/ui_files-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.visual cipherchat.ui_exit cipherchat.ui_files PROPERTIES TIMEOUT 90
        ENVIRONMENT "QT_QUICK_BACKEND=software"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    qt_add_executable(journey_test ../../tests/journey.cpp)
    set_target_properties(journey_test PROPERTIES WIN32_EXECUTABLE FALSE)
    qt_add_resources(journey_test journeyviews PREFIX "/" FILES Lock.qml ${desktop_views})
    target_link_libraries(journey_test PRIVATE cipherchat_panel Qt6::Test)
    add_test(NAME cipherchat.journey COMMAND journey_test -o "${CMAKE_BINARY_DIR}/journey-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.journey PROPERTIES TIMEOUT 90
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE};QT_QUICK_BACKEND=software"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    qt_add_executable(panel_test ../../tests/panel.cpp)
    set_target_properties(panel_test PROPERTIES WIN32_EXECUTABLE FALSE)
    qt_add_resources(panel_test panelviews PREFIX "/" FILES Lock.qml ${desktop_views})
    target_link_libraries(panel_test PRIVATE cipherchat_panel Qt6::Test)
    add_test(NAME cipherchat.panel COMMAND panel_test -o "${CMAKE_BINARY_DIR}/panel-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.panel PROPERTIES TIMEOUT 90
        ENVIRONMENT "TEST_RCC=$<TARGET_FILE:Qt6::rcc>;CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE};QT_QUICK_BACKEND=software"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()

if(BUILD_TESTING AND CIPHERCHAT_CRYPTO)
    qt_add_executable(filebench ../../tests/filebench.cpp)
    set_target_properties(filebench PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(filebench PRIVATE cipherchat_secure Qt6::Test Psapi)
    add_dependencies(filebench chat_server)
    add_test(NAME cipherchat.filebench COMMAND filebench -o "${CMAKE_BINARY_DIR}/filebench-results.txt,txt")
    set_tests_properties(cipherchat.filebench PROPERTIES TIMEOUT 1400
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE};GROUP_SERVER=$<TARGET_FILE:chat_server>"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    qt_add_executable(groups_test ../../tests/groups.cpp)
    qt_add_executable(group_load ../../tests/group_load.cpp)
    set_target_properties(group_load PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(group_load PRIVATE cipherchat_secure Qt6::Test psapi)
    add_dependencies(group_load cipherchat_runtime)
    qt_add_executable(group_capacity ../../tests/group_capacity.cpp)
    set_target_properties(group_capacity PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(group_capacity PRIVATE cipherchat_secure Qt6::Test psapi)
    add_dependencies(group_capacity cipherchat_runtime)
    add_test(NAME cipherchat.group_capacity COMMAND group_capacity)
    set_tests_properties(cipherchat.group_capacity PROPERTIES TIMEOUT 3600 LABELS release
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    add_test(NAME cipherchat.attachments_capacity COMMAND group_capacity --attachments)
    set_tests_properties(cipherchat.attachments_capacity PROPERTIES TIMEOUT 600
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    set_target_properties(groups_test PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(groups_test PRIVATE cipherchat_secure cipherchat_attachments Qt6::Test)
    add_dependencies(groups_test chat_server)
    add_test(NAME cipherchat.groups_state COMMAND groups_test
        roles chain identity restart fanout ledger authorization managed messaging migration
        -o "${CMAKE_BINARY_DIR}/groups-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.groups_state PROPERTIES TIMEOUT 30
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    add_test(NAME cipherchat.group_delay COMMAND groups_test messaging
        -o "${CMAKE_BINARY_DIR}/group-delay-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.group_delay PROPERTIES TIMEOUT 30
        ENVIRONMENT "CIPHERCHAT_DELAY_CLAIM=1;CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    add_test(NAME cipherchat.groups_crash COMMAND groups_test restartDelivery
        -o "${CMAKE_BINARY_DIR}/groups-crash-results.txt,txt" -o -,txt)
    set_tests_properties(cipherchat.groups_crash PROPERTIES TIMEOUT 45
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE};GROUP_SERVER=$<TARGET_FILE:chat_server>"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    add_test(NAME cipherchat.attachments_large COMMAND groups_test transfer -o "${CMAKE_BINARY_DIR}/attachments-large.txt,txt")
    set_tests_properties(cipherchat.attachments_large PROPERTIES TIMEOUT 700
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE};CIPHERCHAT_LARGE_ATTACHMENT=1"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    add_test(NAME cipherchat.attachments_storage COMMAND groups_test blobs blobStorage transfer
        -o "${CMAKE_BINARY_DIR}/attachments-storage-results.txt,txt")
    set_tests_properties(cipherchat.attachments_storage PROPERTIES TIMEOUT 45
        ENVIRONMENT "CERT_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/certs.py;CERT_PYTHON=${Python3_EXECUTABLE}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/cargo/x86_64-pc-windows-msvc/release;PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()
