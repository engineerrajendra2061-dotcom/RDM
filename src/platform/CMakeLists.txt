if(WIN32)
    set(RDM_PLATFORM_SOURCES
        windows/file_ops_windows.cpp
        windows/paths_windows.cpp
    )
elseif(UNIX)
    set(RDM_PLATFORM_SOURCES
        linux/file_ops_linux.cpp
        linux/paths_linux.cpp
    )
else()
    message(FATAL_ERROR "Unsupported platform for rdm_platform.")
endif()

add_library(rdm_platform STATIC
    ${RDM_PLATFORM_SOURCES}
)

add_library(rdm::platform ALIAS rdm_platform)

target_include_directories(rdm_platform
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_platform
    PUBLIC
        rdm::core
)

if(WIN32)
    target_link_libraries(rdm_platform PRIVATE shell32 ole32)
endif()

rdm_apply_compiler_options(rdm_platform)
rdm_apply_sanitizers(rdm_platform)
