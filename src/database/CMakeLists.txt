add_library(rdm_database STATIC
    database_connection.cpp
    download_repository.cpp
)

add_library(rdm::database ALIAS rdm_database)

target_include_directories(rdm_database
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_database
    PUBLIC
        rdm::core
        rdm::downloads
        rdm::platform
        SQLite::SQLite3
)

rdm_apply_compiler_options(rdm_database)
rdm_apply_sanitizers(rdm_database)
