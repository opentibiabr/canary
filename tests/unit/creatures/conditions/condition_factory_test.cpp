/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"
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
		const auto condition = Condition::create(CONDITIONID_COMBAT, type, 5000, 1, true, 7);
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
		const auto condition = Condition::createDamage(CONDITIONID_COMBAT, type, 42);
		ASSERT_TRUE(condition);
		EXPECT_EQ(type, condition->getType());
		EXPECT_EQ(CONDITIONID_COMBAT, condition->getId());
		EXPECT_EQ(42u, condition->getSubId());
		EXPECT_TRUE(Condition::isDamageType(type));
	}
	for (const auto type : otherTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_FALSE(Condition::createDamage(CONDITIONID_COMBAT, type));
		EXPECT_FALSE(Condition::isDamageType(type));
	}
}

TEST(ConditionFactoryTest, ReturnsNothingForTypesThatDoNotExist) {
	for (const auto type : { CONDITION_NONE, CONDITION_AGONY, CONDITION_COUNT }) {
		SCOPED_TRACE(static_cast<int>(type));
		EXPECT_FALSE(Condition::create(CONDITIONID_COMBAT, type, 1000));
		EXPECT_FALSE(Condition::createDamage(CONDITIONID_COMBAT, type));
		EXPECT_FALSE(Condition::isDamageType(type));
	}
}

TEST(ConditionFactoryTest, OnlyTheRightTypeAcceptsEachValue) {
	for (const auto type : otherTypes) {
		SCOPED_TRACE(static_cast<int>(type));
		const auto condition = Condition::create(CONDITIONID_COMBAT, type, 1000);
		EXPECT_FALSE(condition->addDamage(1, 1000, -1));
		EXPECT_FALSE(condition->setDamageSource(SPELL_RUNE));
		EXPECT_EQ(isOneOf(type, { CONDITION_HASTE, CONDITION_PARALYZE }), condition->setSpeedFormula(1, 0, 1, 0));
		EXPECT_EQ(type == CONDITION_OUTFIT, condition->setLook({}));
		EXPECT_EQ(type == CONDITION_FEARED, condition->setCasterPosition(Position(1, 2, 3)));
		EXPECT_EQ(isOneOf(type, { CONDITION_LESSERHEX, CONDITION_INTENSEHEX, CONDITION_GREATERHEX, CONDITION_MENTOROTHER, CONDITION_ATTRIBUTES }), condition->setShieldAttackReduction(1));
	}
}

TEST(ConditionFactoryTest, ConvertsOnlyToATypeWithTheSameEffect) {
	const auto condition = Condition::createDamage(CONDITIONID_COMBAT, CONDITION_FIRE);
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
	EXPECT_TRUE(Condition::create(CONDITIONID_COMBAT, CONDITION_BAKRAGORE, -1, 0, false, 0, true)->isSaved());
	EXPECT_FALSE(Condition::create(CONDITIONID_COMBAT, CONDITION_BAKRAGORE, -1, 0, false, 0, false)->isSaved());
	for (const auto type : { CONDITION_GOSHNARTAINT, CONDITION_ROOTED, CONDITION_SERENE, CONDITION_ATTRIBUTES }) {
		EXPECT_FALSE(Condition::create(CONDITIONID_COMBAT, type, -1, 0, false, 0, true)->isSaved());
	}
}
