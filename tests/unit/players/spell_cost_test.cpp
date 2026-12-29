/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/players/player.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <gtest/gtest.h>
	#include <limits>
	#include <string>
#endif

class SpellCostTest : public ::testing::Test {
protected:
	static void SetUpTestSuite() {
		originalWorkingDirectory = std::filesystem::current_path();
		std::filesystem::current_path(std::filesystem::path { TESTS_SOURCE_DIR });
		originalConfigFile = g_configManager().getConfigFileLua();
		(void)g_configManager().setConfigFileLua("tests/fixture/config/spell_cost_test.lua");
		ASSERT_TRUE(g_configManager().reload());
	}

	static void TearDownTestSuite() {
		(void)g_configManager().setConfigFileLua(originalConfigFile);
		std::filesystem::current_path(originalWorkingDirectory);
		if (std::filesystem::exists(originalConfigFile)) {
			EXPECT_TRUE(g_configManager().reload());
		}
	}

	inline static std::filesystem::path originalWorkingDirectory;
	inline static std::string originalConfigFile;
};

TEST_F(SpellCostTest, UsesWideArithmeticForPercentageManaCosts) {
	auto player = std::make_shared<Player>();
	player->setVarStats(STAT_MAXMANAPOINTS, 1000);

	InstantSpell spell;
	spell.setManaPercent(10);
	EXPECT_EQ(spell.getBaseManaCost(player), 100);
	EXPECT_EQ(spell.getManaCost(player), 100);

	spell.setManaPercent(std::numeric_limits<uint32_t>::max());
	EXPECT_EQ(spell.getBaseManaCost(player), std::numeric_limits<uint32_t>::max());
	EXPECT_EQ(spell.getManaCost(player), std::numeric_limits<uint32_t>::max());
}

TEST_F(SpellCostTest, AppliesTheSameFractionalRateToEveryEffectiveCooldown) {
	auto player = std::make_shared<Player>();
	InstantSpell spell;
	spell.setName("Protocol Test Spell");
	spell.setSpellId(65000);
	spell.setCooldown(1500);
	spell.setGroupCooldown(750);
	spell.setSecondaryCooldown(375);

	EXPECT_EQ(spell.getEffectiveCooldown(player), 1000);
	EXPECT_EQ(spell.getEffectiveGroupCooldown(player), 500);
	EXPECT_EQ(spell.getEffectiveSecondaryGroupCooldown(player), 250);
}
