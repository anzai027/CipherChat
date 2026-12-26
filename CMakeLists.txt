cmake_minimum_required(VERSION 3.22)
project(CipherChat VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CIPHERCHAT_SERVER_ONLY "Build the Linux Signal server without the desktop" OFF)
if(CIPHERCHAT_SERVER_ONLY)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "Use the standard build on Windows")
    endif()
    find_package(Qt6 6.4 REQUIRED COMPONENTS Core Network Sql)
    qt_standard_project_setup(REQUIRES 6.4)
    include(src/network/server.cmake)
    return()
endif()

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 6.9 REQUIRED COMPONENTS Quick Network)
qt_standard_project_setup(REQUIRES 6.9)

if(ANDROID OR IOS)
    add_subdirectory(src/network)
    return()
endif()

add_subdirectory(src/client)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.9 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

option(CIPHERCHAT_CRYPTO "Build the Windows libsignal proof of concept" ON)
if(CIPHERCHAT_CRYPTO)
    add_subdirectory(src/crypto)
endif()

add_subdirectory(src/network)
