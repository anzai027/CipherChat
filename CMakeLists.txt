cmake_minimum_required(VERSION 3.22)
project(CipherChat VERSION 0.7.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Network)
qt_standard_project_setup(REQUIRES 6.8)

add_subdirectory(src/client)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

option(CIPHERCHAT_CRYPTO "Build the Windows libsignal proof of concept" ON)
if(CIPHERCHAT_CRYPTO)
    add_subdirectory(src/crypto)
endif()

add_subdirectory(src/network)
