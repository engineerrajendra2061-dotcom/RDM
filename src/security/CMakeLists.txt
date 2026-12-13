add_library(rdm_security STATIC
    filename_sanitizer.cpp
    sha256.cpp
    url_validator.cpp
)

add_library(rdm::security ALIAS rdm_security)

target_include_directories(rdm_security
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
)

target_link_libraries(rdm_security
    PUBLIC
        rdm::core
    PRIVATE
        OpenSSL::Crypto
)

rdm_apply_compiler_options(rdm_security)
rdm_apply_sanitizers(rdm_security)
