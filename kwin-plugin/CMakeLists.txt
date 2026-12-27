kcoreaddons_add_plugin(kde_gesture_override
    INSTALL_NAMESPACE "kwin/plugins"
    SOURCES
        gestureoverrideplugin.h
        gestureoverrideplugin.cpp
)

set_target_properties(kde_gesture_override PROPERTIES
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED ON
)

target_link_libraries(kde_gesture_override
    PRIVATE
        KWin::kwin
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        KF6::ConfigCore
)
