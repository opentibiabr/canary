/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "condition_test_helpers.hpp"

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/condition_damage.hpp"
#include "creatures/conditions/condition_rules.hpp"
#include "enums/player_icons.hpp"

namespace {
	constexpr std::array damageTypes {
		CONDITION_POISON,
		CONDITION_FIRE,
		CONDITION_ENERGY,
		CONDITION_DROWN,
		CONDITION_FREEZING,
		CONDITION_DAZZLED,
		CONDITION_CURSED,
		CONDITION_BLEEDING,
	};
	constexpr std::array otherTypes {
		CONDITION_HASTE,
		CONDITION_PARALYZE,
		CONDITION_INVISIBLE,
		CONDITION_OUTFIT,
		CONDITION_LIGHT,
		CONDITION_REGENERATION,
		CONDITION_SOUL,
		CONDITION_LESSERHEX,
		CONDITION_INTENSEHEX,
		CONDITION_GREATERHEX,
		CONDITION_MENTOROTHER,
		CONDITION_ATTRIBUTES,
		CONDITION_SPELLCOOLDOWN,
		CONDITION_SPELLGROUPCOOLDOWN,
		CONDITION_MANASHIELD,
		CONDITION_FEARED,
		CONDITION_SERENE,
		CONDITION_ROOTED,
		CONDITION_INFIGHT,
		CONDITION_DRUNK,
		CONDITION_EXHAUST,
		CONDITION_EXHAUST_COMBAT,
		CONDITION_EXHAUST_HEAL,
		CONDITION_MUTED,
		CONDITION_CHANNELMUTEDTICKS,
		CONDITION_YELLTICKS,
		CONDITION_POWERLESS,
		CONDITION_PACIFIED,
		CONDITION_BAKRAGORE,
		CONDITION_GOSHNARTAINT,
	};

	bool isOneOf(ConditionType_t type, std::initializer_list<ConditionType_t> types) {
		return std::ranges::find(types, type) != types.end();
	}

	void expectCreated(ConditionType_t type, int32_t duration) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = 5000, .number = 1, .buff = true, .subId = 7 });
		ASSERT_TRUE(condition);
		EXPECT_EQ(type, condition->getType());
		EXPECT_EQ(CONDITIONID_COMBAT, condition->getId());
		EXPECT_EQ(7u, condition->getSubId());
		EXPECT_TRUE(condition->isBuff());
		EXPECT_TRUE(condition->getIcons().test(static_cast<size_t>(PlayerIcon::PartyBuff)));
		EXPECT_EQ(duration, condition->getDuration());
	}
} // namespace

TEST(ConditionFactoryTest, CreatesEachType) {
	for (const auto type : damageTypes) {
		// The hits give the duration of a damage, not the caller.
		expectCreated(type, 0);
	}
	for (const auto type : otherTypes) {
		expectCreated(type, 5000);
	}
}

TEST(ConditionFactoryTest, CreatesOnlyDamageAsDamage) {
	for (const auto type : damageTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = Condition::createDamage(type, CONDITIONID_COMBAT, 42);
		ASSERT_TRUE(condition);
		EXPECT_EQ(type, condition->getType());
		EXPECT_EQ(CONDITIONID_COMBAT, condition->getId());
		EXPECT_EQ(42u, condition->getSubId());
		EXPECT_TRUE(Condition::isDamageType(type));
	}
	for (const auto type : otherTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_FALSE(Condition::createDamage(type, CONDITIONID_COMBAT));
		EXPECT_FALSE(Condition::isDamageType(type));
	}
}

TEST(ConditionFactoryTest, ReturnsNothingForTypesThatDoNotExist) {
	for (const auto type : { CONDITION_NONE, CONDITION_AGONY, CONDITION_COUNT }) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_FALSE(Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = 1000 }));
		EXPECT_FALSE(Condition::createDamage(type, CONDITIONID_COMBAT));
		EXPECT_FALSE(Condition::isDamageType(type));
	}
}

TEST(ConditionFactoryTest, OnlyTheRightTypeAcceptsEachValue) {
	for (const auto type : otherTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = 1000 });
		EXPECT_FALSE(condition->addDamage(1, 1000, -1));
		EXPECT_FALSE(condition->setDamageSource(SPELL_RUNE));
		EXPECT_EQ(isOneOf(type, { CONDITION_HASTE, CONDITION_PARALYZE }), condition->setSpeedFormula(1, 0, 1, 0));
		EXPECT_EQ(type == CONDITION_OUTFIT, condition->setLook({}));
		EXPECT_EQ(type == CONDITION_FEARED, condition->setCasterPosition(Position(1, 2, 3)));
		EXPECT_EQ(isOneOf(type, { CONDITION_LESSERHEX, CONDITION_INTENSEHEX, CONDITION_GREATERHEX, CONDITION_MENTOROTHER, CONDITION_ATTRIBUTES }), condition->setShieldAttackReduction(1));
	}
}

TEST(ConditionFactoryTest, ConvertsOnlyToATypeWithTheSameEffect) {
	const auto condition = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
	ASSERT_TRUE(condition->addDamage(2, 2000, -10));
	EXPECT_TRUE(condition->convertTo(CONDITION_FREEZING));
	EXPECT_EQ(CONDITION_FREEZING, condition->getType());
	EXPECT_EQ(20, condition->getTotalDamage());
	EXPECT_FALSE(condition->convertTo(CONDITION_HASTE));
	EXPECT_FALSE(condition->convertTo(CONDITION_AGONY));
	EXPECT_EQ(CONDITION_FREEZING, condition->getType());
}

TEST(ConditionFactoryTest, OnlyBakragoreReceivesThePersistentFlag) {
	// A permanent condition is saved only when it has the persistent flag.
	EXPECT_TRUE(Condition::create(CONDITION_BAKRAGORE, { .source = CONDITIONID_COMBAT, .duration = -1, .persistent = true })->isSaved());
	EXPECT_FALSE(Condition::create(CONDITION_BAKRAGORE, { .source = CONDITIONID_COMBAT, .duration = -1 })->isSaved());
	for (const auto type : { CONDITION_GOSHNARTAINT, CONDITION_ROOTED, CONDITION_SERENE, CONDITION_ATTRIBUTES }) {
		EXPECT_FALSE(Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = -1, .persistent = true })->isSaved());
	}
}

TEST(ConditionFactoryTest, EachDamageHasItsCondition) {
	EXPECT_EQ(COMBAT_EARTHDAMAGE, conditions::damageOf(CONDITION_POISON));
	EXPECT_EQ(COMBAT_ICEDAMAGE, conditions::damageOf(CONDITION_FREEZING));
	EXPECT_EQ(CONDITION_BLEEDING, conditions::conditionOf(COMBAT_PHYSICALDAMAGE));
	EXPECT_EQ(CONDITION_CURSED, conditions::conditionOf(COMBAT_DEATHDAMAGE));
	for (const auto type : damageTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_EQ(type, conditions::conditionOf(conditions::damageOf(type)));
	}
	for (const auto type : otherTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_EQ(COMBAT_NONE, conditions::damageOf(type));
	}
	// Numbers without a type are accepted.
	EXPECT_EQ(COMBAT_NONE, conditions::damageOf(static_cast<ConditionType_t>(255)));
	EXPECT_EQ(CONDITION_NONE, conditions::conditionOf(COMBAT_HEALING));
	EXPECT_EQ(CONDITION_NONE, conditions::conditionOf(COMBAT_NONE));
	EXPECT_EQ(CONDITION_NONE, conditions::conditionOf(static_cast<CombatType_t>(255)));
}

TEST(ConditionFactoryTest, MessagesNameTheCondition) {
	EXPECT_EQ("poisoned", conditions::ruleOf(CONDITION_POISON).feeling);
	EXPECT_TRUE(conditions::ruleOf(CONDITION_POISON).toldWhenInflicted);
	// Burning and electrified are told only when they are cleansed.
	for (const auto type : { CONDITION_FIRE, CONDITION_ENERGY }) {
		EXPECT_FALSE(conditions::ruleOf(type).toldWhenInflicted);
		EXPECT_TRUE(conditions::ruleOf(type).canBeCleansed);
		EXPECT_FALSE(conditions::ruleOf(type).feeling.empty());
	}
	EXPECT_EQ(CONDITION_PARALYZE, conditions::ruleOf(CONDITION_HASTE).opposite);
	EXPECT_EQ(CONDITION_HASTE, conditions::ruleOf(CONDITION_PARALYZE).opposite);
}

TEST(ConditionFactoryTest, SpreadsATotalDamageInHits) {
	const auto condition = Condition::createDamage(CONDITION_POISON, CONDITIONID_COMBAT);
	condition->spreadDamage(20, 5, 2000);
	EXPECT_EQ(20, condition->getTotalDamage());
	EXPECT_GT(condition->getDuration(), 0);
	EXPECT_EQ(0, condition->getDuration() % 2000);
	EXPECT_FALSE(Condition::createDamage(CONDITION_HASTE, CONDITIONID_COMBAT, { .minimum = 1, .maximum = 2, .firstHit = 1, .interval = 1000 }));
}

TEST(ConditionFactoryTest, RegenerationOfAnItemIsPermanent) {
	const auto condition = Condition::createRegeneration(static_cast<ConditionId_t>(8), { .health = 3, .healthInterval = 2000, .mana = 4 });
	ASSERT_TRUE(condition);
	EXPECT_EQ(CONDITION_REGENERATION, condition->getType());
	EXPECT_EQ(8, condition->getId());
	EXPECT_TRUE(condition->isPermanent());

	// The interval of the mana was not given, so it is the default one, as in a script.
	const auto expected = Condition::create(CONDITION_REGENERATION, { .source = static_cast<ConditionId_t>(8), .duration = -1 });
	expected->setParameter(CONDITION_PARAM_HEALTHGAIN, 3);
	expected->setParameter(CONDITION_PARAM_HEALTHTICKS, 2000);
	expected->setParameter(CONDITION_PARAM_MANAGAIN, 4);
	EXPECT_EQ(condition_test::save(expected), condition_test::save(condition));

	// The same for the interval of the health.
	const auto withoutIntervals = Condition::createRegeneration(CONDITIONID_COMBAT, { .health = 3, .healthInterval = 0, .mana = 4, .manaInterval = 0 });
	const auto standard = Condition::create(CONDITION_REGENERATION, { .source = CONDITIONID_COMBAT, .duration = -1 });
	standard->setParameter(CONDITION_PARAM_HEALTHGAIN, 3);
	standard->setParameter(CONDITION_PARAM_MANAGAIN, 4);
	EXPECT_EQ(condition_test::save(standard), condition_test::save(withoutIntervals));
}
