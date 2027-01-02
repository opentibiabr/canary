target_sources(
    canary_ut
    PRIVATE aim_at_target_test.cpp
            concoction_state_test.cpp
            cosmetic_ownership_test.cpp
            flat_damage_healing_test.cpp
            mantra_test.cpp
            player_flags_test.cpp
            player_depot_test.cpp
            player_events_test.cpp
            player_item_batch_test.cpp
            reward_iteration_test.cpp
            save_player_systems_test.cpp
            spell_cost_test.cpp
)

add_subdirectory(components)
add_subdirectory(condition)
add_subdirectory(imbuements)
add_subdirectory(vocations)

target_sources(
    canary_ut
    PRIVATE forge_test.cpp
            party_test.cpp
            ip_throttle_prune_test.cpp
            login_queue_test.cpp
            online_names_test.cpp
            ping_timeout_test.cpp
            player_by_guid_test.cpp
)
