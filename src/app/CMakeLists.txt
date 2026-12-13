add_executable(rdm
    main.cpp
)

target_link_libraries(rdm
    PRIVATE
        rdm::core
        rdm::security
        rdm::platform
)

if(RDM_BUILD_UI)
    set_target_properties(rdm PROPERTIES
        AUTOMOC ON
        AUTOUIC ON
        AUTORCC ON
    )
    target_compile_definitions(rdm PRIVATE RDM_WITH_UI=1)
    target_link_libraries(rdm
        PRIVATE
            Qt6::Widgets
            Qt6::Svg
    )
    if(WIN32)
        set_target_properties(rdm PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
endif()

rdm_apply_compiler_options(rdm)
rdm_apply_sanitizers(rdm)

install(TARGETS rdm
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
