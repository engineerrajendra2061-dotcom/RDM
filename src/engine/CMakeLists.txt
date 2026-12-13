add_library(rdm_engine STATIC
    download_engine.cpp
    segment_planner.cpp
)

add_library(rdm::engine ALIAS rdm_engine)

target_include_directories(rdm_engine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_engine
    PUBLIC
        rdm::core
        rdm::security
        rdm::platform
        rdm::networking
        rdm::downloads
)

rdm_apply_compiler_options(rdm_engine)
rdm_apply_sanitizers(rdm_engine)
