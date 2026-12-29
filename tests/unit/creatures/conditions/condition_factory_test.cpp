/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/appearance.hpp"
#include "creatures/conditions/attributes.hpp"
#include "creatures/conditions/cooldowns.hpp"
#include "creatures/conditions/damage.hpp"
#include "creatures/conditions/feared.hpp"
#include "creatures/conditions/regeneration.hpp"
#include "creatures/conditions/speed.hpp"

#include "enums/player_icons.hpp"

namespace {
	template <typename Expected>
	void expectClass(std::initializer_list<ConditionType_t> types) {
		for (const auto type : types) {
			SCOPED_TRACE(static_cast<int>(type));
			const auto condition = Condition::createCondition(CONDITIONID_COMBAT, type, 5000, 1, true, 7);
			ASSERT_TRUE(condition);
			const Condition &created = *condition;
			EXPECT_EQ(typeid(Expected), typeid(created));
			EXPECT_EQ(type, condition->getType());
			EXPECT_EQ(CONDITIONID_COMBAT, condition->getId());
			EXPECT_EQ(7u, condition->getSubId());
			EXPECT_TRUE(condition->getIcons().contains(PlayerIcon::PartyBuff));
			// Damage conditions get their duration from the damage list, not from the factory.
			EXPECT_EQ((std::is_same_v<Expected, ConditionDamage> ? 0 : 5000), condition->getTicks());
		}
	}
} // namespace

TEST(ConditionFactoryTest, CreatesSupportedDamageConditions) {
	constexpr uint32_t testSubId = 42;
	constexpr std::array damageConditionTypes {
		CONDITION_POISON,
		CONDITION_FIRE,
		CONDITION_ENERGY,
		CONDITION_DROWN,
		CONDITION_FREEZING,
		CONDITION_DAZZLED,
		CONDITION_CURSED,
		CONDITION_BLEEDING,
	};

	for (const auto conditionType : damageConditionTypes) {
		const auto condition = Condition::createDamageCondition(CONDITIONID_COMBAT, conditionType, false, testSubId);

		ASSERT_TRUE(condition);
		EXPECT_EQ(conditionType, condition->getType());
		EXPECT_EQ(CONDITIONID_COMBAT, condition->getId());
		EXPECT_EQ(testSubId, condition->getSubId());
	}
}

TEST(ConditionFactoryTest, RejectsNonDamageCondition) {
	EXPECT_FALSE(Condition::createDamageCondition(CONDITIONID_COMBAT, CONDITION_HASTE));
}

TEST(ConditionFactoryTest, RejectsUnsupportedCondition) {
	EXPECT_FALSE(Condition::createDamageCondition(CONDITIONID_COMBAT, CONDITION_AGONY));
}

TEST(ConditionFactoryTest, PreservesGenericDamageConditionCreation) {
	const auto condition = Condition::createCondition(CONDITIONID_COMBAT, CONDITION_FIRE, 0);

	ASSERT_TRUE(condition);
	EXPECT_EQ(CONDITION_FIRE, condition->getType());
	EXPECT_EQ(CONDITIONID_COMBAT, condition->getId());
}

TEST(ConditionFactoryTest, CreatesTheClassOfEachType) {
	expectClass<ConditionDamage>({ CONDITION_POISON, CONDITION_FIRE, CONDITION_ENERGY, CONDITION_DROWN, CONDITION_FREEZING, CONDITION_DAZZLED, CONDITION_CURSED, CONDITION_BLEEDING });
	expectClass<ConditionSpeed>({ CONDITION_HASTE, CONDITION_PARALYZE });
	expectClass<ConditionInvisible>({ CONDITION_INVISIBLE });
	expectClass<ConditionOutfit>({ CONDITION_OUTFIT });
	expectClass<ConditionLight>({ CONDITION_LIGHT });
	expectClass<ConditionRegeneration>({ CONDITION_REGENERATION });
	expectClass<ConditionSoul>({ CONDITION_SOUL });
	expectClass<ConditionAttributes>({ CONDITION_LESSERHEX, CONDITION_INTENSEHEX, CONDITION_GREATERHEX, CONDITION_MENTOROTHER, CONDITION_ATTRIBUTES });
	expectClass<ConditionSpellCooldown>({ CONDITION_SPELLCOOLDOWN });
	expectClass<ConditionSpellGroupCooldown>({ CONDITION_SPELLGROUPCOOLDOWN });
	expectClass<ConditionManaShield>({ CONDITION_MANASHIELD });
	expectClass<ConditionFeared>({ CONDITION_FEARED });
	expectClass<ConditionSerene>({ CONDITION_SERENE });
	expectClass<ConditionGeneric>({ CONDITION_ROOTED, CONDITION_INFIGHT, CONDITION_DRUNK, CONDITION_EXHAUST, CONDITION_EXHAUST_COMBAT, CONDITION_EXHAUST_HEAL, CONDITION_MUTED, CONDITION_CHANNELMUTEDTICKS, CONDITION_YELLTICKS, CONDITION_POWERLESS, CONDITION_PACIFIED, CONDITION_BAKRAGORE, CONDITION_GOSHNARTAINT });
}

TEST(ConditionFactoryTest, ReturnsNothingForTypesWithoutAClass) {
	for (const auto type : { CONDITION_NONE, CONDITION_AGONY, CONDITION_COUNT }) {
		EXPECT_FALSE(Condition::createCondition(CONDITIONID_COMBAT, type, 1000));
	}
}

TEST(ConditionFactoryTest, OnlyBakragoreReceivesThePersistentFlag) {
	// A permanent condition is saved only when it has the persistent flag.
	EXPECT_TRUE(Condition::createCondition(CONDITIONID_COMBAT, CONDITION_BAKRAGORE, -1, 0, false, 0, true)->isPersistent());
	EXPECT_FALSE(Condition::createCondition(CONDITIONID_COMBAT, CONDITION_BAKRAGORE, -1, 0, false, 0, false)->isPersistent());
	for (const auto type : { CONDITION_GOSHNARTAINT, CONDITION_ROOTED, CONDITION_SERENE, CONDITION_ATTRIBUTES }) {
		EXPECT_FALSE(Condition::createCondition(CONDITIONID_COMBAT, type, -1, 0, false, 0, true)->isPersistent());
	}
}
