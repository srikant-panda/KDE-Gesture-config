kcmutils_add_qml_kcm(kcm_kde_gesture_plugin
    SOURCES
        gestureskcm.h
        gestureskcm.cpp
)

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
