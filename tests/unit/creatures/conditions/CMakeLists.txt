target_sources(
    canary_ut
    PRIVATE condition_effects_test.cpp
            condition_factory_test.cpp
            condition_protection_test.cpp
            monster_conditions_test.cpp
            condition_feared_test.cpp
            condition_lifecycle_test.cpp
            condition_serialization_test.cpp
)
