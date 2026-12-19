qt_add_executable(cipherchat WIN32 ../network/window.cpp)
qt_add_resources(cipherchat chat PREFIX "/" BASE "../network" FILES ../network/Chat.qml ../network/Glyph.qml ../network/Avatar.qml ../network/GroupAvatar.qml ../network/MessageStatus.qml ../network/Tool.qml ../network/Theme.qml ../network/brand.png ../network/brand.ico)
