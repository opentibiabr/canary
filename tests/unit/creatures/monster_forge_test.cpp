/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
#endif

#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"

// A raid takes its own monsters out of the forge, and the others of the same type must still be chosen.
TEST(MonsterForgeTest, TakingAMonsterOutOfTheForgeKeepsItsType) {
	const auto type = std::make_shared<MonsterType>("forge test");
	const auto raidMonster = std::make_shared<Monster>(type);
	const auto otherMonster = std::make_shared<Monster>(type);

	raidMonster->setForgeMonster(false);

	EXPECT_FALSE(raidMonster->isForgeCreature());
	EXPECT_TRUE(otherMonster->isForgeCreature());
	EXPECT_TRUE(std::make_shared<Monster>(type)->isForgeCreature());
}

TEST(MonsterForgeTest, AMonsterFollowsItsType) {
	const auto type = std::make_shared<MonsterType>("forge test");
	const auto monster = std::make_shared<Monster>(type);

	type->info.isForgeCreature = false;

	EXPECT_FALSE(monster->isForgeCreature());
	monster->setForgeMonster(true);
	EXPECT_FALSE(monster->isForgeCreature());
}
