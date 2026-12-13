add_library(rdm_downloads STATIC
    destination_resolver.cpp
    download_types.cpp
    file_categorizer.cpp
    meta_storage.cpp
    url_list_io.cpp
)

add_library(rdm::downloads ALIAS rdm_downloads)

target_include_directories(rdm_downloads
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_downloads
    PUBLIC
        rdm::core
        rdm::security
        rdm::platform
)

rdm_apply_compiler_options(rdm_downloads)
rdm_apply_sanitizers(rdm_downloads)
