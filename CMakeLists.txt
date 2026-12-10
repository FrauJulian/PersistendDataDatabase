cmake_minimum_required(VERSION 4.4)

set(CMAKE_C_COMPILER "C:/msys64/ucrt64/bin/gcc.exe")

project(PersistentDataDatabase C)

set(CMAKE_C_STANDARD 23)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)

set(UI_DIR  ${CMAKE_SOURCE_DIR}/src/interface)
set(RES_XML ${UI_DIR}/app.gresource.xml)
set(RES_C   ${CMAKE_BINARY_DIR}/resources.c)

add_custom_command(
        OUTPUT  ${RES_C}
        COMMAND ${GLIB_COMPILE_RESOURCES} ${RES_XML}
        --target=${RES_C} --sourcedir=${UI_DIR} --generate-source
        DEPENDS ${RES_XML}
        ${UI_DIR}/entry/entry_window.ui
        ${UI_DIR}/person/person_window.ui
        ${UI_DIR}/tree/tree_window.ui
        ${UI_DIR}/style.css)

add_executable(PersistentDataDatabase
        src/main.c src/database/database.c src/interface/entry/entry_window.c
        src/interface/person/person_window.c
        src/interface/tree/tree_window.c src/interface/card/person_card.c
        src/models/person.c src/models/person_item.c src/models/address.c
        src/services/data.c src/services/family_tree.c
        ${RES_C})
target_link_libraries(PersistentDataDatabase PRIVATE PkgConfig::GTK4 PkgConfig::SQLITE3)
