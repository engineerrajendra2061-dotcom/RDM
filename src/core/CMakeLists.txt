add_library(rdm_core STATIC
    formatting.cpp
    json.cpp
    logger.cpp
    settings.cpp
    speed_meter.cpp
    uuid.cpp
)

add_library(rdm::core ALIAS rdm_core)

target_include_directories(rdm_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_core
    PUBLIC
        Threads::Threads
)

rdm_apply_compiler_options(rdm_core)
rdm_apply_sanitizers(rdm_core)
