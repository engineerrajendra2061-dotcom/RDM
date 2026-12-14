cmake_minimum_required(VERSION 3.22)

project(RDM
    VERSION 0.1.0
    DESCRIPTION "RDM - Rapid Download Manager"
    HOMEPAGE_URL "https://github.com/rdm-project/rdm"
    LANGUAGES CXX
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(RDM_BUILD_UI "Build Qt 6 desktop application" ON)
option(RDM_BUILD_TESTS "Build automated unit and integration tests" ON)
option(RDM_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(RDM_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(RDM_ENABLE_CLANG_TIDY "Enable clang-tidy static analysis during build" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(GNUInstallDirs)
include(CompilerOptions)
include(Sanitizers)

if(WIN32)
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

if(RDM_ENABLE_CLANG_TIDY)
    find_program(RDM_CLANG_TIDY_EXE NAMES clang-tidy)
    if(RDM_CLANG_TIDY_EXE)
        set(CMAKE_CXX_CLANG_TIDY "${RDM_CLANG_TIDY_EXE}")
    else()
        message(WARNING "RDM_ENABLE_CLANG_TIDY is ON, but clang-tidy was not found.")
    endif()
endif()

find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(CURL REQUIRED)
find_package(SQLite3 REQUIRED)

if(RDM_BUILD_UI)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Svg)
endif()

# Core and platform foundation libraries
add_subdirectory(src/core)
add_subdirectory(src/security)
add_subdirectory(src/platform)
add_subdirectory(src/networking)
add_subdirectory(src/downloads)
add_subdirectory(src/engine)
add_subdirectory(src/database)
add_subdirectory(src/queue)
add_subdirectory(src/scheduler)
add_subdirectory(src/media)
add_subdirectory(src/browser)
if(RDM_BUILD_UI)
    add_subdirectory(src/ui)
endif()
add_subdirectory(src/app)

if(UNIX AND NOT APPLE)
    install(FILES resources/icons/rdm.svg
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps
        RENAME org.rdm.RapidDownloadManager.svg
    )
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/org.rdm.RapidDownloadManager.desktop")
        install(FILES packaging/debian/org.rdm.RapidDownloadManager.desktop
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
        )
    endif()
endif()

install(DIRECTORY extensions/
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/rdm/extensions
)

if(RDM_BUILD_TESTS)
    enable_testing()
    find_package(GTest REQUIRED)
    add_subdirectory(tests)
endif()

set(CPACK_PACKAGE_NAME "rdm")
set(CPACK_PACKAGE_VENDOR "RDM Project")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "RDM — Rapid Download Manager")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "maintainers@rdm-project.org")
include(CPack)
