/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"

TEST(WeaponProficiencyLifecycleTest, DerivedDamageDoesNotApplyElementalPierce) {
	auto attacker = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
	auto attackerGroup = std::make_shared<Group>();
	attackerGroup->flags[Groups::getFlagNumber(PlayerFlags_t::NotGainInFight)] = true;
	attacker->setGroup(attackerGroup);

	auto target = std::make_shared<Monster>(std::make_shared<MonsterType>("elemental pierce target"));
	target->setAbsorbPercent(COMBAT_FIREDAMAGE, 50);
	attacker->weaponProficiency().addElementalPierce(COMBAT_FIREDAMAGE, 0.2);

	int32_t derivedDamage = 100;
	EXPECT_EQ(BLOCK_NONE, target->Creature::blockHit(attacker, COMBAT_FIREDAMAGE, derivedDamage, false, false, false, false));
	EXPECT_EQ(50, derivedDamage);

	int32_t directDamage = 100;
	EXPECT_EQ(BLOCK_NONE, target->Creature::blockHit(attacker, COMBAT_FIREDAMAGE, directDamage, false, false, false, true));
	EXPECT_EQ(60, directDamage);
}

TEST(WeaponProficiencyLifecycleTest, PerfectShotKeepsBonusesForEachRange) {
	Player player;
	player.weaponProficiency().setPerfectShotBonus(3, 11);
	player.weaponProficiency().setPerfectShotBonus(5, 29);
	player.weaponProficiency().setPerfectShotBonus(3, 7);

	EXPECT_EQ(18, player.getPerfectShotDamage(3, false));
	EXPECT_EQ(29, player.getPerfectShotDamage(5, false));
	EXPECT_EQ(0, player.getPerfectShotDamage(4, false));
}
