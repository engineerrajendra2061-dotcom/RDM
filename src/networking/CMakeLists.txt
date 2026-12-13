add_library(rdm_networking STATIC
    curl_easy.cpp
    curl_global.cpp
    http_client.cpp
    http_headers.cpp
    http_prober.cpp
    rate_limiter.cpp
)

add_library(rdm::networking ALIAS rdm_networking)

target_include_directories(rdm_networking
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_networking
    PUBLIC
        rdm::core
        rdm::security
        CURL::libcurl
)

rdm_apply_compiler_options(rdm_networking)
rdm_apply_sanitizers(rdm_networking)
