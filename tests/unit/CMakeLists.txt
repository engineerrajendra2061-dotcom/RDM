add_executable(rdm_unit_tests
    test_core_formatting.cpp
    test_core_json.cpp
    test_core_settings.cpp
    test_core_speed_uuid.cpp
    test_database_repository.cpp
    test_downloads_categorizer.cpp
    test_downloads_destination.cpp
    test_downloads_meta_storage.cpp
    test_downloads_url_list.cpp
    test_engine_segment_planner.cpp
    test_media_parsers.cpp
    test_networking_headers.cpp
    test_platform_file_ops.cpp
    test_platform_paths.cpp
    test_security_filename.cpp
    test_security_sha256.cpp
    test_security_url.cpp
)

target_link_libraries(rdm_unit_tests
    PRIVATE
        rdm::core
        rdm::security
        rdm::platform
        rdm::networking
        rdm::downloads
        rdm::engine
        rdm::database
        rdm::media
        GTest::gtest_main
)

rdm_apply_compiler_options(rdm_unit_tests)
rdm_apply_sanitizers(rdm_unit_tests)

include(GoogleTest)
gtest_discover_tests(rdm_unit_tests)
