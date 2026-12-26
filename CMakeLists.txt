cmake_minimum_required(VERSION 3.22)
project(CipherChat VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.9 REQUIRED COMPONENTS Quick Network)
qt_standard_project_setup(REQUIRES 6.9)

if(NOT IOS)
    message(FATAL_ERROR "Use the iOS toolchain for this build snapshot")
endif()
add_subdirectory(src/network)
