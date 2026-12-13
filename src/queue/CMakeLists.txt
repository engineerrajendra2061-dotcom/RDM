add_library(rdm_queue STATIC
    download_manager.cpp
)

add_library(rdm::queue ALIAS rdm_queue)

target_include_directories(rdm_queue
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_queue
    PUBLIC
        rdm::core
        rdm::security
        rdm::platform
        rdm::networking
        rdm::downloads
        rdm::engine
        rdm::database
)

rdm_apply_compiler_options(rdm_queue)
rdm_apply_sanitizers(rdm_queue)
