qt_add_executable(cipherchat_test startup.cpp)
target_link_libraries(cipherchat_test PRIVATE Qt6::Test)
add_dependencies(cipherchat_test cipherchat)

add_test(NAME cipherchat.startup COMMAND cipherchat_test)
set_tests_properties(cipherchat.startup PROPERTIES
    TIMEOUT 35
    ENVIRONMENT "CIPHERCHAT_EXE=$<TARGET_FILE:cipherchat>"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
)
