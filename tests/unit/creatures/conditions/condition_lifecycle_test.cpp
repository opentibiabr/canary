/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "condition_test_helpers.hpp"

#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "enums/player_icons.hpp"
#include "items/tile.hpp"

using namespace condition_test;

namespace {
	constexpr std::array timedTypes {
		CONDITION_DRUNK,
		CONDITION_SERENE,
		CONDITION_HASTE,
		CONDITION_OUTFIT,
		CONDITION_INVISIBLE,
		CONDITION_ATTRIBUTES,
		CONDITION_SPELLCOOLDOWN,
		CONDITION_SPELLGROUPCOOLDOWN,
		CONDITION_MANASHIELD,
	};

	// Types that refresh with the common rule and accept a missing creature.
	constexpr std::array refreshableTypes {
		CONDITION_DRUNK,
		CONDITION_SERENE,
		CONDITION_SOUL,
		CONDITION_FEARED,
		CONDITION_INVISIBLE,
		CONDITION_SPELLCOOLDOWN,
		CONDITION_SPELLGROUPCOOLDOWN,
	};

	std::shared_ptr<Condition> create(ConditionType_t type, int32_t ticks, uint32_t subId = 0) {
		return Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = ticks, .subId = subId });
	}

	void waitMilliseconds(int64_t milliseconds) {
		const auto limit = OTSYS_TIME() + milliseconds;
		while (OTSYS_TIME() <= limit) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			UPDATE_OTSYS_TIME();
		}
	}

	PlayerIconSet icons(std::initializer_list<PlayerIcon> list) {
		PlayerIconSet set;
		for (const auto icon : list) {
			set.set(static_cast<size_t>(icon));
		}
		return set;
	}
} // namespace

class ConditionLifecycleTest : public ::testing::Test {
protected:
	void SetUp() override {
		UPDATE_OTSYS_TIME();
		m_tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	}

	std::shared_ptr<Monster> createMonster() const {
		auto monster = std::make_shared<Monster>(std::make_shared<MonsterType>("condition owner"));
		monster->setParent(m_tile);
		return monster;
	}

private:
	std::shared_ptr<DynamicTile> m_tile;
};

TEST_F(ConditionLifecycleTest, StartSetsTheEndTime) {
	const auto condition = create(CONDITION_DRUNK, 1000);
	EXPECT_EQ(0, condition->getEndTime());
	ASSERT_TRUE(createMonster()->addCondition(condition));
	EXPECT_EQ(OTSYS_TIME() + 1000, condition->getEndTime());
	EXPECT_EQ(1000, condition->getDuration());
}

TEST_F(ConditionLifecycleTest, ExecuteReducesTicksAndKeepsTheEndTime) {
	for (const auto type : timedTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto monster = createMonster();
		const auto condition = create(type, 1000);
		ASSERT_TRUE(monster->addCondition(condition));
		const auto endTime = condition->getEndTime();
		monster->executeConditions(400);
		EXPECT_EQ(600, condition->getDuration());
		monster->executeConditions(1000);
		EXPECT_EQ(0, condition->getDuration());
		EXPECT_EQ(endTime, condition->getEndTime());
		EXPECT_EQ(condition, monster->getCondition(type));
	}
}

TEST_F(ConditionLifecycleTest, ExpiresWhenTheEndTimePasses) {
	for (const auto type : timedTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto monster = createMonster();
		const auto condition = create(type, 1000);
		ASSERT_TRUE(monster->addCondition(condition));
		condition->setDuration(2);
		monster->executeConditions(1);
		EXPECT_EQ(condition, monster->getCondition(type));
		waitMilliseconds(3);
		monster->executeConditions(1);
		EXPECT_FALSE(monster->getCondition(type));
		EXPECT_FALSE(condition->isRunning());
	}
}

TEST_F(ConditionLifecycleTest, PermanentConditionDoesNotExpire) {
	for (const auto type : timedTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto monster = createMonster();
		const auto condition = create(type, -1);
		EXPECT_EQ(std::numeric_limits<int64_t>::max(), condition->getEndTime());
		ASSERT_TRUE(monster->addCondition(condition));
		monster->executeConditions(100000);
		EXPECT_EQ(-1, condition->getDuration());
		EXPECT_EQ(condition, monster->getCondition(type));
	}
}

TEST_F(ConditionLifecycleTest, RefreshKeepsTheLongestDuration) {
	for (const auto type : refreshableTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = create(type, 0);
		condition->setDuration(5000);

		condition->refresh(nullptr, *create(type, 3000));
		EXPECT_EQ(5000, condition->getDuration());

		condition->refresh(nullptr, *create(type, 8000));
		EXPECT_EQ(8000, condition->getDuration());
		EXPECT_EQ(OTSYS_TIME() + 8000, condition->getEndTime());

		condition->refresh(nullptr, *create(type, -1));
		EXPECT_EQ(-1, condition->getDuration());

		condition->refresh(nullptr, *create(type, 9000));
		EXPECT_EQ(-1, condition->getDuration());
	}
}

TEST_F(ConditionLifecycleTest, PermanentConditionHasNoEndTime) {
	constexpr auto noEnd = std::numeric_limits<int64_t>::max();
	for (const auto type : refreshableTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto refreshed = create(type, 0);
		refreshed->setDuration(5000);
		refreshed->refresh(nullptr, *create(type, -1));
		EXPECT_EQ(noEnd, refreshed->getEndTime());

		// A permanent condition is not replaced by one that ends now.
		refreshed->refresh(nullptr, *create(type, 0));
		EXPECT_EQ(-1, refreshed->getDuration());
	}

	// Scripts create the condition first and set the duration later.
	const auto condition = create(CONDITION_DRUNK, 0);
	condition->setParameter(CONDITION_PARAM_TICKS, -1);
	ASSERT_TRUE(createMonster()->addCondition(condition));
	EXPECT_EQ(noEnd, condition->getEndTime());

	condition->setDuration(1000);
	EXPECT_EQ(OTSYS_TIME() + 1000, condition->getEndTime());
}

TEST_F(ConditionLifecycleTest, RefreshIgnoresAnotherType) {
	for (const auto type : { CONDITION_DRUNK, CONDITION_SERENE, CONDITION_FEARED, CONDITION_SPELLCOOLDOWN }) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = create(type, 0);
		condition->setDuration(5000);
		condition->refresh(nullptr, *create(CONDITION_ROOTED, 9000));
		EXPECT_EQ(5000, condition->getDuration());
	}
}

TEST_F(ConditionLifecycleTest, SoulRefreshCopiesTheGain) {
	const auto condition = create(CONDITION_SOUL, 0);
	const auto stronger = create(CONDITION_SOUL, 6000);
	stronger->setParameter(CONDITION_PARAM_SOULGAIN, 3);
	stronger->setParameter(CONDITION_PARAM_SOULTICKS, 2000);
	condition->refresh(nullptr, *stronger);
	EXPECT_EQ(hex(save(stronger)), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, SavesOnlyConditionsThatCanEnd) {
	EXPECT_TRUE(create(CONDITION_DRUNK, 1000)->isSaved());
	EXPECT_TRUE(Condition::create(CONDITION_DRUNK, { .source = CONDITIONID_DEFAULT, .duration = 1000 })->isSaved());
	EXPECT_FALSE(create(CONDITION_DRUNK, -1)->isSaved());
	EXPECT_FALSE(Condition::create(CONDITION_DRUNK, { .source = CONDITIONID_RING, .duration = 1000 })->isSaved());
}

TEST_F(ConditionLifecycleTest, KeepsSomeConditionsOnDeath) {
	constexpr bool withoutSkillLoss = true;
	EXPECT_TRUE(create(CONDITION_DRUNK, 1000)->leavesOnDeath(!withoutSkillLoss));
	EXPECT_FALSE(create(CONDITION_DRUNK, -1)->leavesOnDeath(!withoutSkillLoss));
	EXPECT_FALSE(create(CONDITION_DRUNK, -1)->leavesOnDeath(withoutSkillLoss));
	const auto bakragore = Condition::create(CONDITION_BAKRAGORE, { .source = CONDITIONID_DEFAULT, .duration = 1000, .persistent = true });
	EXPECT_FALSE(bakragore->leavesOnDeath(!withoutSkillLoss));
	EXPECT_TRUE(bakragore->leavesOnDeath(withoutSkillLoss));
	for (const auto type : { CONDITION_SPELLCOOLDOWN, CONDITION_SPELLGROUPCOOLDOWN, CONDITION_MUTED, CONDITION_GOSHNARTAINT }) {
		EXPECT_FALSE(create(type, 1000)->leavesOnDeath(!withoutSkillLoss));
		EXPECT_TRUE(create(type, 1000)->leavesOnDeath(withoutSkillLoss));
	}
}

TEST_F(ConditionLifecycleTest, ShowsTheIconOfEachType) {
	const std::vector<std::pair<ConditionType_t, PlayerIconSet>> expected {
		{ CONDITION_POISON, icons({ PlayerIcon::Poison }) },
		{ CONDITION_FIRE, icons({ PlayerIcon::Burn }) },
		{ CONDITION_ENERGY, icons({ PlayerIcon::Energy }) },
		{ CONDITION_DROWN, icons({ PlayerIcon::Drowning }) },
		{ CONDITION_FREEZING, icons({ PlayerIcon::Freezing }) },
		{ CONDITION_DAZZLED, icons({ PlayerIcon::Dazzled }) },
		{ CONDITION_CURSED, icons({ PlayerIcon::Cursed }) },
		{ CONDITION_BLEEDING, icons({ PlayerIcon::Bleeding }) },
		{ CONDITION_HASTE, icons({ PlayerIcon::Haste }) },
		{ CONDITION_PARALYZE, icons({ PlayerIcon::Paralyze }) },
		{ CONDITION_FEARED, icons({ PlayerIcon::Feared }) },
		{ CONDITION_MANASHIELD, icons({ PlayerIcon::ManaShield }) },
		{ CONDITION_INFIGHT, icons({ PlayerIcon::Swords }) },
		{ CONDITION_DRUNK, icons({ PlayerIcon::Drunk }) },
		{ CONDITION_ROOTED, icons({ PlayerIcon::Rooted }) },
		{ CONDITION_LESSERHEX, icons({ PlayerIcon::LesserHex }) },
		{ CONDITION_INTENSEHEX, icons({ PlayerIcon::IntenseHex }) },
		{ CONDITION_GREATERHEX, icons({ PlayerIcon::GreaterHex }) },
		{ CONDITION_POWERLESS, icons({ PlayerIcon::Powerless }) },
		{ CONDITION_MENTOROTHER, icons({ PlayerIcon::MentorOther }) },
		{ CONDITION_SERENE, icons({}) },
		{ CONDITION_OUTFIT, icons({}) },
		{ CONDITION_LIGHT, icons({}) },
		{ CONDITION_ATTRIBUTES, icons({}) },
		{ CONDITION_INVISIBLE, icons({}) },
	};
	for (const auto &[type, expectedIcons] : expected) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_EQ(expectedIcons, create(type, 1000)->getIcons());
	}

	EXPECT_EQ(icons({ PlayerIcon::GoshnarTaint1 }), create(CONDITION_GOSHNARTAINT, 1000, 1)->getIcons());
	EXPECT_EQ(icons({ PlayerIcon::GoshnarTaint5 }), create(CONDITION_GOSHNARTAINT, 1000, 5)->getIcons());
	EXPECT_EQ(icons({}), create(CONDITION_GOSHNARTAINT, 1000, 6)->getIcons());

	const auto newManaShield = create(CONDITION_MANASHIELD, 1000);
	newManaShield->setParameter(CONDITION_PARAM_MANASHIELD, 1);
	EXPECT_EQ(icons({ PlayerIcon::NewManaShield }), newManaShield->getIcons());
}

TEST_F(ConditionLifecycleTest, CommonParametersAreStored) {
	const auto condition = create(CONDITION_DRUNK, 1000);
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_TICKS, 2000));
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_SUBID, 4));
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_BUFF_SPELL, 1));
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_SOUND_TICK, 5));
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_SOUND_ADD, 6));
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_OWNER, 7));
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_DRAIN_BODY, 1));
	EXPECT_FALSE(condition->setParameter(CONDITION_PARAM_SPEED, 1));
	EXPECT_FALSE(condition->setCasterPosition(Position(1, 2, 3)));
	EXPECT_EQ(hex(header({ .type = 12, .ticks = 2000, .buff = 1, .subId = 4, .tickSound = 5, .addSound = 6 }).data()), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, ParametersOfEachEffect) {
	const auto light = create(CONDITION_LIGHT, 1000);
	EXPECT_TRUE(light->setParameter(CONDITION_PARAM_TICKS, 2000));
	EXPECT_EQ(2000, light->getDuration());
	EXPECT_TRUE(light->setParameter(CONDITION_PARAM_LIGHT_LEVEL, 0));
	EXPECT_TRUE(light->setParameter(CONDITION_PARAM_LIGHT_COLOR, 30));
	auto lightBytes = header({ .type = 9, .ticks = 2000 });
	lightBytes.attribute(16).add<uint32_t>(30);
	lightBytes.attribute(17).add<uint32_t>(1);
	lightBytes.attribute(18).add<uint32_t>(0);
	lightBytes.attribute(19).add<uint32_t>(0);
	EXPECT_EQ(hex(lightBytes.data()), hex(save(light)));

	const auto speed = create(CONDITION_HASTE, 1000);
	EXPECT_TRUE(speed->setParameter(CONDITION_PARAM_TICKS, 2000));
	EXPECT_EQ(2000, speed->getDuration());
	EXPECT_TRUE(speed->setParameter(CONDITION_PARAM_OWNER, 1));
	EXPECT_TRUE(speed->setParameter(CONDITION_PARAM_SPEED, -10));
	EXPECT_EQ(CONDITION_PARALYZE, speed->getType());
	EXPECT_TRUE(speed->setParameter(CONDITION_PARAM_SPEED, 10));
	EXPECT_EQ(CONDITION_HASTE, speed->getType());

	const auto damage = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
	EXPECT_TRUE(damage->setParameter(CONDITION_PARAM_FORCEUPDATE, 1));
	EXPECT_TRUE(damage->setParameter(CONDITION_PARAM_MINVALUE, -100));
	EXPECT_TRUE(damage->setParameter(CONDITION_PARAM_MAXVALUE, -300));
	EXPECT_EQ(200, damage->getTotalDamage());

	const auto feared = create(CONDITION_FEARED, 1000);
	EXPECT_TRUE(feared->setCasterPosition(Position(1, 2, 3)));
}

TEST_F(ConditionLifecycleTest, MeleeParametersChangeThreeSkills) {
	const auto condition = create(CONDITION_ATTRIBUTES, 1000);
	EXPECT_TRUE(condition->setParameter(CONDITION_PARAM_SKILL_MELEE, 5));
	const auto expected = create(CONDITION_ATTRIBUTES, 1000);
	expected->setParameter(CONDITION_PARAM_SKILL_CLUB, 5);
	expected->setParameter(CONDITION_PARAM_SKILL_SWORD, 5);
	expected->setParameter(CONDITION_PARAM_SKILL_AXE, 5);
	EXPECT_EQ(hex(save(expected)), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, ShieldAttackReductionIsLimitedAndTracked) {
	const auto condition = create(CONDITION_ATTRIBUTES, 1000);
	EXPECT_EQ(0u, condition->getRevision());
	EXPECT_FALSE(condition->setShieldAttackReduction(51));
	EXPECT_EQ(0, condition->getShieldAttackReduction());
	EXPECT_EQ(0u, condition->getRevision());
	EXPECT_TRUE(condition->setShieldAttackReduction(50));
	EXPECT_EQ(50, condition->getShieldAttackReduction());
	EXPECT_EQ(1u, condition->getRevision());

	// A renewed condition is not the one that an earlier attack used.
	const auto newer = create(CONDITION_ATTRIBUTES, 5000);
	ASSERT_TRUE(newer->setShieldAttackReduction(20));
	const auto monster = createMonster();
	ASSERT_TRUE(monster->addCondition(condition));
	ASSERT_TRUE(monster->addCondition(newer));
	EXPECT_EQ(20, condition->getShieldAttackReduction());
	EXPECT_EQ(2u, condition->getRevision());
}

TEST_F(ConditionLifecycleTest, DamageListFollowsTheAmount) {
	EXPECT_EQ((std::vector<int32_t> { 5, 5, 4, 4, 3, 3, 3, 3, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }), Condition::generateDamageHits(50, 5));
	EXPECT_TRUE(Condition::generateDamageHits(0, 5).empty());
	EXPECT_TRUE(Condition::generateDamageHits(50, 0).empty());
}

TEST_F(ConditionLifecycleTest, StartBuildsTheDamageList) {
	const auto condition = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
	condition->setParameter(CONDITION_PARAM_DELAYED, 1);
	condition->setParameter(CONDITION_PARAM_MINVALUE, 10);
	condition->setParameter(CONDITION_PARAM_MAXVALUE, 10);
	condition->setParameter(CONDITION_PARAM_STARTVALUE, 5);
	condition->setParameter(CONDITION_PARAM_TICKINTERVAL, 3000);
	ASSERT_TRUE(createMonster()->addCondition(condition));

	const auto hits = Condition::generateDamageHits(10, 5);
	auto expected = header({ .type = 2, .ticks = static_cast<int32_t>(hits.size()) * 3000 });
	expected.attribute(8).add<uint8_t>(1);
	expected.attribute(26).add<int32_t>(0);
	for (const auto hit : hits) {
		expected.attribute(10).add<int32_t>(3000).add<int32_t>(-hit).add<int32_t>(3000);
	}
	EXPECT_EQ(hex(expected.data()), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, DamageWithoutValuesDoesNotStart) {
	EXPECT_FALSE(createMonster()->addCondition(Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT)));
}

TEST_F(ConditionLifecycleTest, PeriodicDamageIsPermanent) {
	const auto condition = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
	EXPECT_TRUE(condition->addDamage(-1, 2000, 15));
	EXPECT_EQ(-1, condition->getDuration());
	EXPECT_FALSE(condition->addDamage(1, 2000, 15));
	EXPECT_FALSE(condition->isSaved());
}

TEST_F(ConditionLifecycleTest, StrongerDamageReplacesTheCurrentOne) {
	const auto monster = createMonster();
	const auto create = [](int32_t rounds, int32_t value) {
		const auto condition = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
		condition->setParameter(CONDITION_PARAM_DELAYED, 1);
		condition->addDamage(rounds, 2000, value);
		return condition;
	};
	const auto condition = create(2, -10);
	const auto original = hex(save(condition));

	condition->refresh(monster, *create(1, -20));
	EXPECT_EQ(original, hex(save(condition))) << "same total damage";

	const auto stronger = create(3, -10);
	condition->refresh(monster, *stronger);
	EXPECT_EQ(hex(save(stronger)), hex(save(condition)));

	const auto forced = create(1, -1);
	forced->setParameter(CONDITION_PARAM_FORCEUPDATE, 1);
	condition->refresh(monster, *forced);
	EXPECT_EQ(1, condition->getTotalDamage());
}

TEST_F(ConditionLifecycleTest, OnlyTheFirstRollsMakeADrunkCreatureStumble) {
	constexpr std::array sides { DIRECTION_NORTH, DIRECTION_EAST, DIRECTION_SOUTH, DIRECTION_WEST };
	for (int32_t roll = 0; roll <= conditions::lastDrunkRoll; ++roll) {
		const auto step = conditions::drunkStep(DIRECTION_SOUTHEAST, roll);
		if (roll < 4) {
			EXPECT_EQ(sides[roll], step) << roll;
		} else if (roll == 4) {
			EXPECT_EQ(DIRECTION_SOUTHEAST, step);
		} else {
			EXPECT_FALSE(step.has_value()) << roll;
		}
	}
}
