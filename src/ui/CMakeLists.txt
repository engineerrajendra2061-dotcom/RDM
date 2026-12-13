add_library(rdm_ui STATIC
    themes/theme_manager.hpp
    themes/theme_manager.cpp
    models/download_table_model.hpp
    models/download_table_model.cpp
    widgets/progress_bar_delegate.hpp
    widgets/progress_bar_delegate.cpp
    dialogs/add_download_dialog.hpp
    dialogs/add_download_dialog.cpp
    dialogs/batch_download_dialog.hpp
    dialogs/batch_download_dialog.cpp
    dialogs/download_properties_dialog.hpp
    dialogs/download_properties_dialog.cpp
    dialogs/settings_dialog.hpp
    dialogs/settings_dialog.cpp
    dialogs/scheduler_dialog.hpp
    dialogs/scheduler_dialog.cpp
    dialogs/browser_integration_dialog.hpp
    dialogs/browser_integration_dialog.cpp
    dialogs/media_download_dialog.hpp
    dialogs/media_download_dialog.cpp
    dialogs/about_dialog.hpp
    dialogs/about_dialog.cpp
    windows/main_window.hpp
    windows/main_window.cpp
    ${CMAKE_SOURCE_DIR}/resources/rdm_resources.qrc
)

add_library(rdm::ui ALIAS rdm_ui)

set_target_properties(rdm_ui PROPERTIES
    AUTOMOC ON
    AUTOUIC ON
    AUTORCC ON
)

target_include_directories(rdm_ui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/src>
)

target_link_libraries(rdm_ui
    PUBLIC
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
        Qt6::Widgets
        Qt6::Svg
)

rdm_apply_compiler_options(rdm_ui)
rdm_apply_sanitizers(rdm_ui)
