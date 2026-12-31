target_sources(
    canary_ut
    PRIVATE creature_event_subscriptions_test.cpp
            creature_events_scripts_test.cpp
            creature_events_test.cpp
            event_callback_manager_test.cpp
            event_type_functions_test.cpp
            event_registration_test.cpp
            global_event_scheduler_test.cpp
            global_events_test.cpp
            monster_set_type_test.cpp
            network_message_functions_test.cpp
            lua_docgen_typed_test.cpp
            lua_functions_loader_test.cpp
            lua_shell_access_test.cpp
            script_function_test.cpp
            world_functions_test.cpp
)
