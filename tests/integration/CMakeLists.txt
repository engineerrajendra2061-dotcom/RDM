add_executable(rdm_integration_tests
    test_browser_ipc.cpp
    test_engine_downloads.cpp
    test_media_integration.cpp
    test_networking_http.cpp
    test_queue_scheduler.cpp
)

target_include_directories(rdm_integration_tests
    PRIVATE
        ${CMAKE_SOURCE_DIR}/tests/fixtures
)

target_link_libraries(rdm_integration_tests
    PRIVATE
        rdm::core
        rdm::security
        rdm::platform
        rdm::networking
        rdm::downloads
        rdm::engine
        rdm::database
        rdm::queue
        rdm::scheduler
        rdm::media
        rdm::browser
        GTest::gtest_main
)

if(WIN32)
    target_link_libraries(rdm_integration_tests PRIVATE ws2_32)
endif()

rdm_apply_compiler_options(rdm_integration_tests)
rdm_apply_sanitizers(rdm_integration_tests)

include(GoogleTest)
gtest_discover_tests(rdm_integration_tests)
