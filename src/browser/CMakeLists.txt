if(WIN32)
    set(RDM_BROWSER_PLATFORM_SOURCES ipc_windows.cpp)
elseif(UNIX)
    set(RDM_BROWSER_PLATFORM_SOURCES ipc_linux.cpp)
else()
    message(FATAL_ERROR "Unsupported platform for rdm_browser.")
endif()

add_library(rdm_browser STATIC
    native_messaging.cpp
    ipc_common.cpp
    manifest_installer.cpp
    ${RDM_BROWSER_PLATFORM_SOURCES}
)

add_library(rdm::browser ALIAS rdm_browser)

target_include_directories(rdm_browser
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_browser
    PUBLIC
        rdm::core
        rdm::platform
        rdm::security
        Threads::Threads
)

if(WIN32)
    target_link_libraries(rdm_browser PRIVATE advapi32)
endif()

rdm_apply_compiler_options(rdm_browser)
rdm_apply_sanitizers(rdm_browser)

add_executable(rdm-native-host
    native_host_main.cpp
)

target_link_libraries(rdm-native-host
    PRIVATE
        rdm::browser
)

rdm_apply_compiler_options(rdm-native-host)
rdm_apply_sanitizers(rdm-native-host)

install(TARGETS rdm-native-host
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
