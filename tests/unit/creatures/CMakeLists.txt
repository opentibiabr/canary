add_subdirectory(chat)
add_subdirectory(conditions)
target_sources(
    canary_ut
    PRIVATE combat_target_without_tile_test.cpp
            monster_forge_test.cpp
            spell_formulas_test.cpp
)
