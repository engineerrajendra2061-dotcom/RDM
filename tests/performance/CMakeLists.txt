add_executable(rdm_performance_benchmarks
    bench_segmented_download.cpp
)

target_include_directories(rdm_performance_benchmarks
    PRIVATE
        ${CMAKE_SOURCE_DIR}/tests/fixtures
)

target_link_libraries(rdm_performance_benchmarks
    PRIVATE
        rdm::core
        rdm::security
        rdm::platform
        rdm::networking
        rdm::downloads
        rdm::engine
        GTest::gtest_main
)

if(WIN32)
    target_link_libraries(rdm_performance_benchmarks PRIVATE ws2_32)
endif()

rdm_apply_compiler_options(rdm_performance_benchmarks)
rdm_apply_sanitizers(rdm_performance_benchmarks)

include(GoogleTest)
gtest_discover_tests(rdm_performance_benchmarks)
