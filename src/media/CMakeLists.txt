add_library(rdm_media STATIC
    dash_parser.cpp
    hls_parser.cpp
    media_inspector.cpp
)

add_library(rdm::media ALIAS rdm_media)

target_include_directories(rdm_media
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_media
    PUBLIC
        rdm::core
        rdm::security
        rdm::platform
        rdm::networking
        rdm::engine
)

rdm_apply_compiler_options(rdm_media)
rdm_apply_sanitizers(rdm_media)
