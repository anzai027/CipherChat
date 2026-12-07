qt_add_executable(cipherchat WIN32 main.cpp)
target_link_libraries(cipherchat PRIVATE Qt6::Quick)
set_target_properties(cipherchat PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

qt_add_qml_module(cipherchat
    URI CipherChat
    QML_FILES Main.qml
)
