cmake_minimum_required(VERSION 4.4)

set(CMAKE_C_COMPILER "C:/msys64/ucrt64/bin/gcc.exe")

project(PersistentDataDatabase C)

set(CMAKE_C_STANDARD 23)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)

add_executable(PersistentDataDatabase src/main.c)
target_link_libraries(PersistentDataDatabase PRIVATE PkgConfig::GTK4)