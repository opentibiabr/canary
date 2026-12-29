#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/players/player.hpp"

TEST(PlayerAimAtTargetTest, KeepsOneCanonicalSetOfEnabledSpellIds) {
	auto player = std::make_shared<Player>();
	const auto &enabledSpellIds = player->getAimAtTargetSpells();

	EXPECT_TRUE(enabledSpellIds.empty());
	player->updateAimAtTargetSpells(43, true);
	player->updateAimAtTargetSpells(43, true);
	player->updateAimAtTargetSpells(59, true);

	EXPECT_EQ(2, enabledSpellIds.size());
	EXPECT_TRUE(enabledSpellIds.contains(43));
	EXPECT_TRUE(enabledSpellIds.contains(59));

	player->updateAimAtTargetSpells(43, false);
	EXPECT_FALSE(enabledSpellIds.contains(43));
	EXPECT_TRUE(enabledSpellIds.contains(59));
}
