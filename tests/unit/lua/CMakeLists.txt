target_sources(
    canary_ut
    PRIVATE event_callback_manager_test.cpp
            network_message_functions_test.cpp
            raids_test.cpp
            lua_docgen_typed_test.cpp
            lua_functions_loader_test.cpp
            lua_shell_access_test.cpp
            world_functions_test.cpp
)
