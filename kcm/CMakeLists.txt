kcmutils_add_qml_kcm(kcm_kde_gesture_plugin
    SOURCES
        gestureskcm.h
        gestureskcm.cpp
        ../command-runner/commandvalidator.h
        ../command-runner/commandvalidator.cpp
)

target_include_directories(kcm_kde_gesture_plugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../command-runner)

target_link_libraries(kcm_kde_gesture_plugin
    PRIVATE
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Quick
        KF6::KCMUtilsQuick
        KF6::ConfigCore
        KF6::CoreAddons
        KF6::I18n
)
