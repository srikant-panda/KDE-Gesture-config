find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)

add_executable(test_command_validator
    test_command_validator.cpp
    ../command-runner/commandvalidator.h
    ../command-runner/commandvalidator.cpp
)
target_include_directories(test_command_validator PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../command-runner)
target_link_libraries(test_command_validator PRIVATE Qt6::Core Qt6::Test)
add_test(NAME test_command_validator COMMAND test_command_validator)

add_executable(test_action_registry_config
    test_action_registry_config.cpp
)
target_compile_definitions(test_action_registry_config PRIVATE
    SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)
target_link_libraries(test_action_registry_config PRIVATE Qt6::Core Qt6::Qml Qt6::Test)
add_test(NAME test_action_registry_config COMMAND test_action_registry_config)
