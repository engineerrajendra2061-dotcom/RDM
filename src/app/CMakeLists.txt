set(RDM_APP_SOURCES
    main.cpp
)

if(WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/packaging/windows/rdm.rc")
    list(APPEND RDM_APP_SOURCES "${CMAKE_SOURCE_DIR}/packaging/windows/rdm.rc")
endif()

add_executable(rdm ${RDM_APP_SOURCES})

target_link_libraries(rdm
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
            rdm::ui
            Qt6::Widgets
            Qt6::Svg
    )
    if(WIN32)
        set_target_properties(rdm PROPERTIES WIN32_EXECUTABLE TRUE)
        if(MSVC)
            target_link_options(rdm PRIVATE "/ENTRY:mainCRTStartup")
        endif()
    endif()
endif()

rdm_apply_compiler_options(rdm)
rdm_apply_sanitizers(rdm)

install(TARGETS rdm
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
