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
add_subdirectory(src/app)

if(RDM_BUILD_TESTS)
    enable_testing()
    find_package(GTest REQUIRED)
    add_subdirectory(tests)
endif()
