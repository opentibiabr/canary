target_sources(
    canary_ut
    PRIVATE network/connection/connection_write_diagnostics_test.cpp
            network/message/networkmessage_test.cpp
            network/protocol/market_payload_test.cpp
            network/protocol/creature_icon_payload_test.cpp
            network/protocol/cyclopedia_combat_stats_payload_test.cpp
            network/protocol/cyclopedia_consumables_test.cpp
            network/protocol/cyclopedia_store_summary_payload_test.cpp
            network/protocol/forge_history_payload_test.cpp
            network/protocol/game_news_test.cpp
            network/protocol/imbuing_dialog_payload_test.cpp
            network/protocol/inventory_ids_payload_test.cpp
            network/protocol/offence_stats_payload_test.cpp
            network/protocol/spell_data_modification_payload_test.cpp
            network/protocol/spell_target_config_payload_test.cpp
            network/protocol/multiprotocol_test.cpp
)
