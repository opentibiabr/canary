/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "condition_test_helpers.hpp"

#include "enums/player_icons.hpp"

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

	// Classes that refresh with the common rule and accept a missing creature.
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
		return Condition::createCondition(CONDITIONID_COMBAT, type, ticks, 0, false, subId);
	}

	void waitMilliseconds(int64_t milliseconds) {
		const auto limit = OTSYS_TIME() + milliseconds;
		while (OTSYS_TIME() <= limit) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			UPDATE_OTSYS_TIME();
		}
	}
} // namespace

class ConditionLifecycleTest : public ::testing::Test {
protected:
	void SetUp() override {
		UPDATE_OTSYS_TIME();
	}
};

TEST_F(ConditionLifecycleTest, StartSetsTheEndTime) {
	const auto condition = create(CONDITION_DRUNK, 1000);
	EXPECT_EQ(0, condition->getEndTime());
	ASSERT_TRUE(condition->startCondition(nullptr));
	EXPECT_EQ(OTSYS_TIME() + 1000, condition->getEndTime());
	EXPECT_EQ(1000, condition->getTicks());
}

TEST_F(ConditionLifecycleTest, ExecuteReducesTicksAndKeepsTheEndTime) {
	for (const auto type : timedTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = create(type, 0);
		condition->setTicks(1000);
		const auto endTime = condition->getEndTime();
		EXPECT_TRUE(condition->executeCondition(nullptr, 400));
		EXPECT_EQ(600, condition->getTicks());
		EXPECT_TRUE(condition->executeCondition(nullptr, 1000));
		EXPECT_EQ(0, condition->getTicks());
		EXPECT_EQ(endTime, condition->getEndTime());
	}
}

TEST_F(ConditionLifecycleTest, ExpiresWhenTheEndTimePasses) {
	for (const auto type : timedTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = create(type, 0);
		condition->setTicks(2);
		EXPECT_TRUE(condition->executeCondition(nullptr, 1));
		waitMilliseconds(3);
		EXPECT_FALSE(condition->executeCondition(nullptr, 1));
	}
}

TEST_F(ConditionLifecycleTest, PermanentConditionDoesNotExpire) {
	for (const auto type : timedTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = create(type, -1);
		EXPECT_EQ(std::numeric_limits<int64_t>::max(), condition->getEndTime());
		EXPECT_TRUE(condition->executeCondition(nullptr, 100000));
		EXPECT_EQ(-1, condition->getTicks());
	}
}

TEST_F(ConditionLifecycleTest, RefreshKeepsTheLongestDuration) {
	for (const auto type : refreshableTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = create(type, 0);
		condition->setTicks(5000);

		condition->addCondition(nullptr, create(type, 3000));
		EXPECT_EQ(5000, condition->getTicks());

		condition->addCondition(nullptr, create(type, 8000));
		EXPECT_EQ(8000, condition->getTicks());
		EXPECT_EQ(OTSYS_TIME() + 8000, condition->getEndTime());

		condition->addCondition(nullptr, create(type, -1));
		EXPECT_EQ(-1, condition->getTicks());

		condition->addCondition(nullptr, create(type, 9000));
		EXPECT_EQ(-1, condition->getTicks());
	}
}

TEST_F(ConditionLifecycleTest, PermanentConditionHasNoEndTime) {
	constexpr auto noEnd = std::numeric_limits<int64_t>::max();
	for (const auto type : refreshableTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto refreshed = create(type, 0);
		refreshed->setTicks(5000);
		refreshed->addCondition(nullptr, create(type, -1));
		EXPECT_EQ(noEnd, refreshed->getEndTime());

		// A permanent condition is not replaced by one that ends now.
		refreshed->addCondition(nullptr, create(type, 0));
		EXPECT_EQ(-1, refreshed->getTicks());
	}

	// Scripts create the condition first and set the duration later.
	const auto condition = create(CONDITION_DRUNK, 0);
	condition->setParam(CONDITION_PARAM_TICKS, -1);
	ASSERT_TRUE(condition->startCondition(nullptr));
	EXPECT_EQ(noEnd, condition->getEndTime());

	condition->setTicks(1000);
	EXPECT_EQ(OTSYS_TIME() + 1000, condition->getEndTime());
}

TEST_F(ConditionLifecycleTest, RefreshIgnoresAnotherType) {
	for (const auto type : { CONDITION_DRUNK, CONDITION_SERENE, CONDITION_FEARED, CONDITION_SPELLCOOLDOWN }) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = create(type, 0);
		condition->setTicks(5000);
		condition->addCondition(nullptr, create(CONDITION_ROOTED, 9000));
		EXPECT_EQ(5000, condition->getTicks());
	}
}

TEST_F(ConditionLifecycleTest, SoulRefreshCopiesTheGain) {
	const auto condition = create(CONDITION_SOUL, 0);
	const auto stronger = create(CONDITION_SOUL, 6000);
	stronger->setParam(CONDITION_PARAM_SOULGAIN, 3);
	stronger->setParam(CONDITION_PARAM_SOULTICKS, 2000);
	condition->addCondition(nullptr, stronger);
	EXPECT_EQ(hex(save(stronger)), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, SavesOnlyConditionsThatCanEnd) {
	EXPECT_TRUE(create(CONDITION_DRUNK, 1000)->isPersistent());
	EXPECT_TRUE(Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_DRUNK, 1000)->isPersistent());
	EXPECT_FALSE(create(CONDITION_DRUNK, -1)->isPersistent());
	EXPECT_FALSE(Condition::createCondition(CONDITIONID_RING, CONDITION_DRUNK, 1000)->isPersistent());
}

TEST_F(ConditionLifecycleTest, KeepsSomeConditionsOnDeath) {
	EXPECT_TRUE(create(CONDITION_DRUNK, 1000)->isRemovableOnDeath());
	EXPECT_FALSE(create(CONDITION_DRUNK, -1)->isRemovableOnDeath());
	EXPECT_FALSE(Condition::createCondition(CONDITIONID_DEFAULT, CONDITION_BAKRAGORE, 1000, 0, false, 0, true)->isRemovableOnDeath());
	for (const auto type : { CONDITION_SPELLCOOLDOWN, CONDITION_SPELLGROUPCOOLDOWN, CONDITION_MUTED, CONDITION_GOSHNARTAINT }) {
		EXPECT_FALSE(create(type, 1000)->isRemovableOnDeath());
	}
}

TEST_F(ConditionLifecycleTest, ShowsTheIconOfEachType) {
	using Icons = std::unordered_set<PlayerIcon>;
	const std::vector<std::pair<ConditionType_t, Icons>> expected {
		{ CONDITION_POISON, { PlayerIcon::Poison } },
		{ CONDITION_FIRE, { PlayerIcon::Burn } },
		{ CONDITION_ENERGY, { PlayerIcon::Energy } },
		{ CONDITION_DROWN, { PlayerIcon::Drowning } },
		{ CONDITION_FREEZING, { PlayerIcon::Freezing } },
		{ CONDITION_DAZZLED, { PlayerIcon::Dazzled } },
		{ CONDITION_CURSED, { PlayerIcon::Cursed } },
		{ CONDITION_BLEEDING, { PlayerIcon::Bleeding } },
		{ CONDITION_HASTE, { PlayerIcon::Haste } },
		{ CONDITION_PARALYZE, { PlayerIcon::Paralyze } },
		{ CONDITION_FEARED, { PlayerIcon::Feared } },
		{ CONDITION_MANASHIELD, { PlayerIcon::ManaShield } },
		{ CONDITION_INFIGHT, { PlayerIcon::Swords } },
		{ CONDITION_DRUNK, { PlayerIcon::Drunk } },
		{ CONDITION_ROOTED, { PlayerIcon::Rooted } },
		{ CONDITION_LESSERHEX, { PlayerIcon::LesserHex } },
		{ CONDITION_INTENSEHEX, { PlayerIcon::IntenseHex } },
		{ CONDITION_GREATERHEX, { PlayerIcon::GreaterHex } },
		{ CONDITION_POWERLESS, { PlayerIcon::Powerless } },
		{ CONDITION_MENTOROTHER, { PlayerIcon::MentorOther } },
		{ CONDITION_SERENE, {} },
		{ CONDITION_OUTFIT, {} },
		{ CONDITION_LIGHT, {} },
		{ CONDITION_ATTRIBUTES, {} },
		{ CONDITION_INVISIBLE, {} },
	};
	for (const auto &[type, icons] : expected) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_EQ(icons, create(type, 1000)->getIcons());
	}

	EXPECT_EQ(Icons { PlayerIcon::GoshnarTaint1 }, create(CONDITION_GOSHNARTAINT, 1000, 1)->getIcons());
	EXPECT_EQ(Icons { PlayerIcon::GoshnarTaint5 }, create(CONDITION_GOSHNARTAINT, 1000, 5)->getIcons());
	EXPECT_EQ(Icons {}, create(CONDITION_GOSHNARTAINT, 1000, 6)->getIcons());

	const auto newManaShield = create(CONDITION_MANASHIELD, 1000);
	newManaShield->setParam(CONDITION_PARAM_MANASHIELD, 1);
	EXPECT_EQ(Icons { PlayerIcon::NewManaShield }, newManaShield->getIcons());
}

TEST_F(ConditionLifecycleTest, CommonParametersAreStored) {
	const auto condition = create(CONDITION_DRUNK, 1000);
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_TICKS, 2000));
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_SUBID, 4));
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_BUFF_SPELL, 1));
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_SOUND_TICK, 5));
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_SOUND_ADD, 6));
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_OWNER, 7));
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_DRAIN_BODY, 1));
	EXPECT_FALSE(condition->setParam(CONDITION_PARAM_SPEED, 1));
	EXPECT_FALSE(condition->setPositionParam(CONDITION_PARAM_CASTER_POSITION, Position(1, 2, 3)));
	EXPECT_EQ(hex(header({ .type = 12, .ticks = 2000, .buff = 1, .subId = 4, .tickSound = 5, .addSound = 6 }).data()), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, SetParamResultOfEachClass) {
	// The value is stored even in the cases that return false.
	const auto light = create(CONDITION_LIGHT, 1000);
	EXPECT_FALSE(light->setParam(CONDITION_PARAM_TICKS, 2000));
	EXPECT_EQ(2000, light->getTicks());
	EXPECT_TRUE(light->setParam(CONDITION_PARAM_LIGHT_LEVEL, 0));
	EXPECT_TRUE(light->setParam(CONDITION_PARAM_LIGHT_COLOR, 30));
	auto lightBytes = header({ .type = 9, .ticks = 2000 });
	lightBytes.attribute(16).add<uint32_t>(30);
	lightBytes.attribute(17).add<uint32_t>(1);
	lightBytes.attribute(18).add<uint32_t>(0);
	lightBytes.attribute(19).add<uint32_t>(0);
	EXPECT_EQ(hex(lightBytes.data()), hex(save(light)));

	const auto speed = create(CONDITION_HASTE, 1000);
	EXPECT_FALSE(speed->setParam(CONDITION_PARAM_TICKS, 2000));
	EXPECT_EQ(2000, speed->getTicks());
	EXPECT_TRUE(speed->setParam(CONDITION_PARAM_OWNER, 1));
	EXPECT_TRUE(speed->setParam(CONDITION_PARAM_SPEED, -10));
	EXPECT_EQ(CONDITION_PARALYZE, speed->getType());
	EXPECT_TRUE(speed->setParam(CONDITION_PARAM_SPEED, 10));
	EXPECT_EQ(CONDITION_HASTE, speed->getType());

	const auto damage = Condition::createDamageCondition(CONDITIONID_COMBAT, CONDITION_FIRE);
	EXPECT_TRUE(damage->setParam(CONDITION_PARAM_FORCEUPDATE, 1));
	EXPECT_TRUE(damage->doForceUpdate());
	EXPECT_FALSE(damage->setParam(CONDITION_PARAM_MINVALUE, -100));
	EXPECT_FALSE(damage->setParam(CONDITION_PARAM_MAXVALUE, -300));
	EXPECT_EQ(200, damage->getTotalDamage());

	const auto feared = create(CONDITION_FEARED, 1000);
	EXPECT_TRUE(feared->setPositionParam(CONDITION_PARAM_CASTER_POSITION, Position(1, 2, 3)));
	EXPECT_FALSE(feared->setPositionParam(CONDITION_PARAM_OWNER, Position(1, 2, 3)));
}

TEST_F(ConditionLifecycleTest, MeleeParametersChangeThreeSkills) {
	const auto condition = create(CONDITION_ATTRIBUTES, 1000);
	EXPECT_TRUE(condition->setParam(CONDITION_PARAM_SKILL_MELEE, 5));
	const auto expected = create(CONDITION_ATTRIBUTES, 1000);
	expected->setParam(CONDITION_PARAM_SKILL_CLUB, 5);
	expected->setParam(CONDITION_PARAM_SKILL_SWORD, 5);
	expected->setParam(CONDITION_PARAM_SKILL_AXE, 5);
	EXPECT_EQ(hex(save(expected)), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, ShieldAttackReductionIsLimitedAndTracked) {
	const auto condition = create(CONDITION_ATTRIBUTES, 1000)->static_self_cast<ConditionAttributes>();
	EXPECT_EQ(0u, condition->getShieldAttackRevision());
	condition->setShieldAttackDamageReductionBonus(80);
	EXPECT_EQ(50, condition->getShieldAttackDamageReductionBonus());
	condition->setShieldAttackDamageReductionBonus(-1);
	EXPECT_EQ(0, condition->getShieldAttackDamageReductionBonus());
	EXPECT_EQ(2u, condition->getShieldAttackRevision());
}

TEST_F(ConditionLifecycleTest, DamageListFollowsTheAmount) {
	std::list<int32_t> list;
	ConditionDamage::generateDamageList(-50, 5, list);
	EXPECT_EQ((std::list<int32_t> { 5, 5, 4, 4, 3, 3, 3, 3, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }), list);
}

TEST_F(ConditionLifecycleTest, StartBuildsTheDamageList) {
	const auto condition = Condition::createDamageCondition(CONDITIONID_COMBAT, CONDITION_FIRE);
	condition->setParam(CONDITION_PARAM_DELAYED, 1);
	condition->setParam(CONDITION_PARAM_MINVALUE, 10);
	condition->setParam(CONDITION_PARAM_MAXVALUE, 10);
	condition->setParam(CONDITION_PARAM_STARTVALUE, 5);
	condition->setParam(CONDITION_PARAM_TICKINTERVAL, 3000);
	ASSERT_TRUE(condition->startCondition(nullptr));

	std::list<int32_t> hits;
	ConditionDamage::generateDamageList(10, 5, hits);
	auto expected = header({ .type = 2, .ticks = static_cast<int32_t>(hits.size()) * 3000 });
	expected.attribute(8).add<uint8_t>(1);
	expected.attribute(26).add<int32_t>(0);
	for (const auto hit : hits) {
		expected.attribute(10).add<int32_t>(3000).add<int32_t>(-hit).add<int32_t>(3000);
	}
	EXPECT_EQ(hex(expected.data()), hex(save(condition)));
}

TEST_F(ConditionLifecycleTest, DamageWithoutValuesDoesNotStart) {
	EXPECT_FALSE(Condition::createDamageCondition(CONDITIONID_COMBAT, CONDITION_FIRE)->startCondition(nullptr));
}

TEST_F(ConditionLifecycleTest, PeriodicDamageIsPermanent) {
	const auto condition = Condition::createDamageCondition(CONDITIONID_COMBAT, CONDITION_FIRE);
	EXPECT_TRUE(condition->addDamage(-1, 2000, 15));
	EXPECT_EQ(-1, condition->getTicks());
	EXPECT_FALSE(condition->addDamage(1, 2000, 15));
	EXPECT_FALSE(condition->isPersistent());
}

TEST_F(ConditionLifecycleTest, StrongerDamageReplacesTheCurrentOne) {
	const auto create = [](int32_t rounds, int32_t value) {
		const auto condition = Condition::createDamageCondition(CONDITIONID_COMBAT, CONDITION_FIRE);
		condition->setParam(CONDITION_PARAM_DELAYED, 1);
		condition->addDamage(rounds, 2000, value);
		return condition;
	};
	const auto condition = create(2, -10);
	const auto original = hex(save(condition));

	condition->addCondition(nullptr, create(1, -20));
	EXPECT_EQ(original, hex(save(condition))) << "same total damage";

	const auto stronger = create(3, -10);
	condition->addCondition(nullptr, stronger);
	EXPECT_EQ(hex(save(stronger)), hex(save(condition)));

	const auto forced = create(1, -1);
	forced->setParam(CONDITION_PARAM_FORCEUPDATE, 1);
	condition->addCondition(nullptr, forced);
	EXPECT_EQ(1, condition->getTotalDamage());
}
