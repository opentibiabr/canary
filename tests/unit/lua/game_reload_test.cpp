/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "config/configmanager.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/players/components/wheel/wheel_definitions.hpp"
#include "game/functions/game_reload.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "lua/functions/creatures/combat/spell_functions.hpp"

#include <appearances.pb.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <fstream>
	#include <random>
#endif

/// Reloads a data pack that has one spell of the wheel. The other files do not exist, so the reload itself answers false.
class GameReloadTest : public ScriptEventsTest {
protected:
	void SetUp() override {
		ScriptEventsTest::SetUp();
		m_previousFolder = std::filesystem::current_path();
		m_otherTypes = std::exchange(Item::items.getItems(), std::vector<ItemType>(1));
		m_otherAppearances = std::exchange(g_game().m_appearancesPtr, std::make_unique<Canary::protobuf::appearances::Appearances>());
		SpellFunctions::init(g_luaEnvironment().getLuaState());
		lua_settop(g_luaEnvironment().getLuaState(), 0);

		m_folder = std::filesystem::temp_directory_path() / fmt::format("canary_reload_test_{:08x}", std::random_device {}());
		const auto scripts = m_folder / "pack" / "scripts";
		std::filesystem::create_directories(scripts);
		std::filesystem::create_directories(m_folder / "core" / "scripts" / "lib");
		m_previousConfig = g_configManager().getConfigFileLua();
		const auto config = m_folder / "config.lua";
		std::ofstream(config) << "coreDirectory = \"core\"\ndataPackDirectory = \"pack\"\n";
		(void)g_configManager().setConfigFileLua(config.string());
		ASSERT_TRUE(g_configManager().reload());
		ASSERT_EQ("pack", g_configManager().getString(DATA_DIRECTORY));
		std::ofstream(scripts / "fierce_berserk.lua") << R"(
			local spell = Spell("instant")
			spell:onCastSpell(function() return true end)
			spell:name("Fierce Berserk")
			spell:words("exori gran")
			spell:register()
		)";
		std::filesystem::current_path(m_folder);

		g_spells().clear();
	}

	void TearDown() override {
		g_spells().clear();
		g_game().m_appearancesPtr = std::move(m_otherAppearances);
		Item::items.getItems() = std::move(m_otherTypes);
		(void)g_configManager().setConfigFileLua(m_previousConfig);
		std::filesystem::current_path(m_previousFolder);
		std::filesystem::remove_all(m_folder);
		ScriptEventsTest::TearDown();
	}

private:
	std::filesystem::path m_previousFolder;
	std::filesystem::path m_folder;
	std::string m_previousConfig;
	std::vector<ItemType> m_otherTypes;
	std::unique_ptr<Canary::protobuf::appearances::Appearances> m_otherAppearances;
};

TEST_F(GameReloadTest, TheSpellsKeepWhatTheWheelGivesToThem) {
	std::shared_ptr<InstantSpell> previous;
	for (const int reload : { 1, 2 }) {
		SCOPED_TRACE(reload);
		(void)GameReload::init(Reload_t::RELOAD_TYPE_SCRIPTS);
		lua_settop(g_luaEnvironment().getLuaState(), 0);

		const auto spell = g_spells().getInstantSpellByName("Fierce Berserk");
		ASSERT_NE(nullptr, spell);
		EXPECT_NE(previous, spell) << "the reload makes new spells";
		EXPECT_TRUE(spell->getWheelOfDestinyUpgraded());
		EXPECT_EQ(30, spell->getWheelOfDestinyBoost(WheelSpellBoost_t::MANA, WheelSpellGrade_t::REGULAR));
		EXPECT_EQ(10, spell->getWheelOfDestinyBoost(WheelSpellBoost_t::DAMAGE, WheelSpellGrade_t::UPGRADED));
		previous = spell;
	}
}
