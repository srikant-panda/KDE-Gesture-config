add_executable(kde-gesture-command-runner
    commandvalidator.h
    commandvalidator.cpp
    main.cpp
)

target_link_libraries(kde-gesture-command-runner
    PRIVATE
        Qt6::Core
        Qt6::DBus
        KF6::ConfigCore
)

install(TARGETS kde-gesture-command-runner DESTINATION ${KDE_INSTALL_BINDIR})

set(COMMAND_RUNNER_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/kde-gesture-command-runner")
configure_file(
    org.kde.gestureplugin.CommandRunner.service.in
    "${CMAKE_CURRENT_BINARY_DIR}/org.kde.gestureplugin.CommandRunner.service"
    @ONLY
)

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/org.kde.gestureplugin.CommandRunner.service"
    DESTINATION "${KDE_INSTALL_DATADIR}/dbus-1/services"
)
