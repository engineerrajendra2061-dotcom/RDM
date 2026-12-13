add_library(rdm_scheduler STATIC
    scheduler_service.cpp
)

add_library(rdm::scheduler ALIAS rdm_scheduler)

target_include_directories(rdm_scheduler
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_scheduler
    PUBLIC
        rdm::core
        rdm::database
        rdm::queue
)

rdm_apply_compiler_options(rdm_scheduler)
rdm_apply_sanitizers(rdm_scheduler)
