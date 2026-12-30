add_subdirectory(chat)
add_subdirectory(conditions)
target_sources(
    canary_ut
    PRIVATE monster_forge_test.cpp
)
