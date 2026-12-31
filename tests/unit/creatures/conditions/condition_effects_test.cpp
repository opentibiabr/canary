/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "condition_test_helpers.hpp"

#include "config/configmanager.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/conditions/player_conditions.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "items/tile.hpp"
#include "kv/in_memory_kv.hpp"
#include "lib/di/container.hpp"
#include "lua/callbacks/event_callback.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/scripts/scripts.hpp"

using namespace condition_test;

namespace {
	// Stands in for a script of the outfit event: runs an action once, before the outfit changes.
	class OnceScript {
	public:
		std::function<void()> action;

		// Gives its function to the callback. It must live longer than the callback.
		void bind(EventCallback &callback) {
			auto &scripts = g_scripts().getScriptInterface();
			ASSERT_TRUE(scripts.initState());
			lua_pushlightuserdata(scripts.getLuaState(), this);
			lua_pushcclosure(scripts.getLuaState(), run, 1);
			ASSERT_TRUE(callback.loadFunction());
		}

	private:
		static int run(lua_State* L) {
			auto* script = static_cast<OnceScript*>(lua_touserdata(L, lua_upvalueindex(1)));
			// The reference to the creature is released here, because no garbage is collected before the end of the test.
			if (auto* creature = static_cast<std::shared_ptr<Creature>*>(lua_touserdata(L, 1))) {
				creature->reset();
			}
			if (const auto once = std::exchange(script->action, nullptr)) {
				once();
			}
			lua_pushboolean(L, 1);
			return 1;
		}
	};
} // namespace

/**
 * Checks what the conditions do to a creature that is not connected to a client.
 */
class ConditionEffectsTest : public ::testing::Test {
protected:
	// Skills, soul and monster health need the vocations and the default configuration.
	static void SetUpTestSuite() {
		originalWorkingDirectory = std::filesystem::current_path();
		originalConfigFile = g_configManager().getConfigFileLua();
		std::filesystem::current_path(TESTS_SOURCE_DIR);
		(void)g_configManager().setConfigFileLua("config.lua.dist");
		ASSERT_TRUE(g_configManager().reload());
		ASSERT_TRUE(g_vocations().reload());
	}

	static void TearDownTestSuite() {
		(void)g_configManager().setConfigFileLua(originalConfigFile);
		std::filesystem::current_path(originalWorkingDirectory);
	}

	void SetUp() override {
		UPDATE_OTSYS_TIME();
		tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
		player = std::make_shared<Player>();
		player->setGroup(std::make_shared<Group>());
		player->setParent(tile);
		ASSERT_TRUE(player->setVocation(1));
	}

	std::shared_ptr<Monster> createMonster() const {
		auto monster = std::make_shared<Monster>(std::make_shared<MonsterType>("condition target"));
		monster->setParent(tile);
		return monster;
	}

	// A monster with speed 220 and 50 of its 100 health.
	std::shared_ptr<Monster> createHurtMonster() const {
		const auto monster = createMonster();
		monster->setBaseSpeed(220);
		monster->setSpeed(0);
		monster->changeHealth(-50);
		return monster;
	}

	static std::shared_ptr<Condition> createRuneParalysis() {
		const auto condition = create(CONDITION_PARALYZE, 6000);
		condition->setSpeedFormula(-1.0f, 0.0f, -1.0f, 0.0f);
		return condition;
	}

	// The heal of 20 that a monster file declares with the name "combat".
	static std::shared_ptr<BaseSpell> createMonsterHeal() {
		const auto spell = std::make_shared<MonsterSpell>();
		spell->name = "combat";
		spell->combatType = COMBAT_HEALING;
		spell->minCombatValue = 20;
		spell->maxCombatValue = 20;
		spellBlock_t spellBlock;
		return g_monsters().deserializeSpell(spell, spellBlock, "condition target") ? spellBlock.spell : nullptr;
	}

	std::vector<std::shared_ptr<Condition>> cleansable() const {
		return PlayerConditions(*player).cleansable();
	}

	static std::shared_ptr<Condition> create(ConditionType_t type, int32_t ticks, int32_t param = 0, uint32_t subId = 0) {
		return Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = ticks, .number = param, .subId = subId });
	}

	static std::shared_ptr<Condition> createOutfit(uint16_t itemId, uint32_t subId = 0) {
		Outfit_t outfit;
		outfit.lookTypeEx = itemId;
		const auto condition = create(CONDITION_OUTFIT, 5000, 0, subId);
		condition->setLook(outfit);
		return condition;
	}

	// Adds the condition while the script listens to the outfit event.
	static bool addWithOutfitEvent(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Condition> &condition, OnceScript &script) {
		const auto callback = std::make_shared<EventCallback>("condition-effects-test", false);
		callback->setType(EventCallback_t::creatureOnChangeOutfit);
		script.bind(*callback);
		EXPECT_TRUE(g_callbacks().addCallback(callback));
		const bool added = creature->addCondition(condition);
		g_callbacks().clear();
		return added;
	}

	std::shared_ptr<DynamicTile> tile;
	std::shared_ptr<Player> player;

private:
	inline static std::filesystem::path originalWorkingDirectory;
	inline static std::string originalConfigFile;
};

TEST_F(ConditionEffectsTest, AttributesAreAppliedReplacedAndRemoved) {
	const auto baseHealth = player->getMaxHealth();
	const auto baseSkill = player->getSkillLevel(SKILL_FISHING);

	const auto first = create(CONDITION_ATTRIBUTES, 5000);
	first->setParameter(CONDITION_PARAM_SKILL_FISHING, 20);
	first->setParameter(CONDITION_PARAM_STAT_MAXHITPOINTS, 100);
	first->setParameter(CONDITION_PARAM_ABSORB_FIREPERCENT, 10);
	first->setParameter(CONDITION_PARAM_INCREASE_ICEPERCENT, 15);
	first->setParameter(CONDITION_PARAM_CHARM_CHANCE_MODIFIER, 5);
	first->setParameter(CONDITION_PARAM_BUFF_DAMAGEDEALT, 120);
	ASSERT_TRUE(player->addCondition(first));
	EXPECT_EQ(baseSkill + 20, player->getSkillLevel(SKILL_FISHING));
	EXPECT_EQ(baseHealth + 100, player->getMaxHealth());
	EXPECT_EQ(10, player->getAbsorbPercent(COMBAT_FIREDAMAGE));
	EXPECT_EQ(15, player->getIncreasePercent(COMBAT_ICEDAMAGE));
	EXPECT_EQ(5, player->getCharmChanceModifier());
	EXPECT_EQ(120, player->getBuff(BUFF_DAMAGEDEALT));

	// The new values replace the old ones, they are not added.
	const auto second = create(CONDITION_ATTRIBUTES, 9000);
	second->setParameter(CONDITION_PARAM_SKILL_FISHING, 7);
	second->setParameter(CONDITION_PARAM_ABSORB_FIREPERCENT, 30);
	ASSERT_TRUE(player->addCondition(second));
	EXPECT_EQ(first, player->getCondition(CONDITION_ATTRIBUTES));
	EXPECT_EQ(9000, first->getDuration());
	EXPECT_EQ(1u, first->getRevision());
	EXPECT_EQ(baseSkill + 7, player->getSkillLevel(SKILL_FISHING));
	EXPECT_EQ(baseHealth, player->getMaxHealth());
	EXPECT_EQ(30, player->getAbsorbPercent(COMBAT_FIREDAMAGE));
	EXPECT_EQ(0, player->getIncreasePercent(COMBAT_ICEDAMAGE));
	EXPECT_EQ(0, player->getCharmChanceModifier());
	EXPECT_EQ(100, player->getBuff(BUFF_DAMAGEDEALT));

	player->removeCondition(CONDITION_ATTRIBUTES);
	EXPECT_EQ(baseSkill, player->getSkillLevel(SKILL_FISHING));
	EXPECT_EQ(baseHealth, player->getMaxHealth());
	EXPECT_EQ(0, player->getAbsorbPercent(COMBAT_FIREDAMAGE));
}

TEST_F(ConditionEffectsTest, ManyAttributesInAnyOrderAreCopiedAndUndone) {
	// More values than a condition keeps inside itself, set out of order.
	const std::vector<std::pair<ConditionParam_t, skills_t>> skills {
		{ CONDITION_PARAM_SKILL_FISHING, SKILL_FISHING },
		{ CONDITION_PARAM_SKILL_FIST, SKILL_FIST },
		{ CONDITION_PARAM_SKILL_SHIELD, SKILL_SHIELD },
		{ CONDITION_PARAM_SKILL_CLUB, SKILL_CLUB },
		{ CONDITION_PARAM_SKILL_DISTANCE, SKILL_DISTANCE },
		{ CONDITION_PARAM_SKILL_AXE, SKILL_AXE },
		{ CONDITION_PARAM_SKILL_SWORD, SKILL_SWORD },
	};
	const auto original = create(CONDITION_ATTRIBUTES, 5000);
	original->setParameter(CONDITION_PARAM_STAT_MAXHITPOINTS, 100);
	std::map<skills_t, int32_t> before;
	int32_t amount = 0;
	for (const auto &[parameter, skill] : skills) {
		before[skill] = player->getSkillLevel(skill);
		original->setParameter(parameter, ++amount);
	}
	original->setParameter(CONDITION_PARAM_BUFF_DAMAGEDEALT, 120);
	const auto baseHealth = player->getMaxHealth();

	ASSERT_TRUE(player->addCondition(original->clone()));
	amount = 0;
	for (const auto &[parameter, skill] : skills) {
		EXPECT_EQ(before[skill] + ++amount, player->getSkillLevel(skill));
	}
	EXPECT_EQ(baseHealth + 100, player->getMaxHealth());
	EXPECT_EQ(120, player->getBuff(BUFF_DAMAGEDEALT));

	player->removeCondition(CONDITION_ATTRIBUTES);
	for (const auto &[skill, level] : before) {
		EXPECT_EQ(level, player->getSkillLevel(skill));
	}
	EXPECT_EQ(baseHealth, player->getMaxHealth());
	EXPECT_EQ(100, player->getBuff(BUFF_DAMAGEDEALT));
}

TEST_F(ConditionEffectsTest, NegativeIncreaseIsUndone) {
	const auto first = create(CONDITION_ATTRIBUTES, 5000);
	first->setParameter(CONDITION_PARAM_INCREASE_ICEPERCENT, -20);
	ASSERT_TRUE(player->addCondition(first));
	EXPECT_EQ(-20, player->getIncreasePercent(COMBAT_ICEDAMAGE));

	const auto second = create(CONDITION_ATTRIBUTES, 9000);
	second->setParameter(CONDITION_PARAM_INCREASE_ICEPERCENT, -10);
	ASSERT_TRUE(player->addCondition(second));
	EXPECT_EQ(-10, player->getIncreasePercent(COMBAT_ICEDAMAGE));

	player->removeCondition(CONDITION_ATTRIBUTES);
	EXPECT_EQ(0, player->getIncreasePercent(COMBAT_ICEDAMAGE));
}

TEST_F(ConditionEffectsTest, CharmChanceIsUndoneOnAnyCreature) {
	const auto monster = createMonster();
	const auto condition = create(CONDITION_ATTRIBUTES, 5000);
	condition->setParameter(CONDITION_PARAM_CHARM_CHANCE_MODIFIER, 5);
	ASSERT_TRUE(monster->addCondition(condition));
	EXPECT_EQ(5, monster->getCharmChanceModifier());

	monster->removeCondition(CONDITION_ATTRIBUTES);
	EXPECT_EQ(0, monster->getCharmChanceModifier());
}

TEST_F(ConditionEffectsTest, DefenseStaysDisabledWhenTheConditionIsRefreshed) {
	const auto monster = createMonster();
	monster->addDefense(1000);
	const auto blocks = [&monster] {
		// A creature can block once for each second.
		monster->Creature::onThink(1000);
		int32_t damage = 10;
		return monster->blockHit(nullptr, COMBAT_PHYSICALDAMAGE, damage, true) == BLOCK_DEFENSE;
	};
	const auto disableDefense = [](int32_t ticks) {
		const auto condition = create(CONDITION_ATTRIBUTES, ticks);
		condition->setParameter(CONDITION_PARAM_DISABLE_DEFENSE, 1);
		return condition;
	};
	ASSERT_TRUE(blocks());

	ASSERT_TRUE(monster->addCondition(disableDefense(5000)));
	EXPECT_FALSE(blocks());
	ASSERT_TRUE(monster->addCondition(disableDefense(9000)));
	EXPECT_FALSE(blocks());

	// Another condition that does not change the defense keeps it disabled.
	ASSERT_TRUE(monster->addCondition(create(CONDITION_ATTRIBUTES, 5000, 0, 1)));
	EXPECT_FALSE(blocks());

	// A refresh that no longer disables the defense restores it.
	ASSERT_TRUE(monster->addCondition(create(CONDITION_ATTRIBUTES, 12000)));
	EXPECT_TRUE(blocks());
	ASSERT_TRUE(monster->addCondition(disableDefense(15000)));
	EXPECT_FALSE(blocks());
	monster->removeCondition(CONDITION_ATTRIBUTES);
	EXPECT_TRUE(blocks());
}

TEST_F(ConditionEffectsTest, DefenseStaysDisabledWhileOneConditionDisablesIt) {
	const auto monster = createMonster();
	monster->addDefense(1000);
	const auto blocks = [&monster] {
		monster->Creature::onThink(1000);
		int32_t damage = 10;
		return monster->blockHit(nullptr, COMBAT_PHYSICALDAMAGE, damage, true) == BLOCK_DEFENSE;
	};
	std::vector<std::shared_ptr<Condition>> added;
	for (const uint32_t subId : { 1, 2 }) {
		const auto condition = create(CONDITION_ATTRIBUTES, 5000, 0, subId);
		condition->setParameter(CONDITION_PARAM_DISABLE_DEFENSE, 1);
		ASSERT_TRUE(monster->addCondition(condition));
		added.push_back(condition);
	}
	monster->removeCondition(added.front());
	EXPECT_FALSE(blocks());
	monster->removeCondition(added.back());
	EXPECT_TRUE(blocks());
}

TEST_F(ConditionEffectsTest, HasteAndParalysisRemoveEachOther) {
	const auto base = player->getSpeed();
	ASSERT_TRUE(player->addCondition(create(CONDITION_HASTE, 5000, 40)));
	ASSERT_TRUE(player->addCondition(create(CONDITION_PARALYZE, 5000, -20)));
	EXPECT_FALSE(player->getCondition(CONDITION_HASTE));
	EXPECT_EQ(base - 20, player->getSpeed());
	ASSERT_TRUE(player->addCondition(create(CONDITION_HASTE, 5000, 40)));
	EXPECT_FALSE(player->getCondition(CONDITION_PARALYZE));
	EXPECT_EQ(base + 40, player->getSpeed());
}

TEST_F(ConditionEffectsTest, HealOfAMonsterRemovesItsParalysis) {
	const auto monster = createHurtMonster();
	const auto heal = createMonsterHeal();
	ASSERT_TRUE(heal);
	ASSERT_EQ(50, monster->getHealth());
	ASSERT_TRUE(monster->addCondition(createRuneParalysis()));
	ASSERT_EQ(40, monster->getSpeed());

	ASSERT_TRUE(heal->castSpell(monster, monster));
	EXPECT_EQ(70, monster->getHealth());
	EXPECT_FALSE(monster->getCondition(CONDITION_PARALYZE));
	EXPECT_EQ(220, monster->getSpeed());
}

TEST_F(ConditionEffectsTest, HealOfAMonsterKeepsItsOtherConditions) {
	const auto monster = createHurtMonster();
	const auto heal = createMonsterHeal();
	ASSERT_TRUE(heal);
	ASSERT_TRUE(monster->addCondition(create(CONDITION_HASTE, 5000, 40)));
	ASSERT_TRUE(monster->addCondition(create(CONDITION_DRUNK, 5000)));
	ASSERT_TRUE(monster->addCondition(createRuneParalysis()));
	ASSERT_EQ(80, monster->getSpeed());

	ASSERT_TRUE(heal->castSpell(monster, monster));
	EXPECT_FALSE(monster->getCondition(CONDITION_PARALYZE));
	EXPECT_TRUE(monster->getCondition(CONDITION_HASTE));
	EXPECT_TRUE(monster->getCondition(CONDITION_DRUNK));
	EXPECT_EQ(260, monster->getSpeed());
}

TEST_F(ConditionEffectsTest, HealThatIsRefusedKeepsTheParalysis) {
	const auto heal = createMonsterHeal();
	ASSERT_TRUE(heal);
	const auto health = player->getHealth();
	ASSERT_TRUE(player->addCondition(create(CONDITION_PARALYZE, 5000, -20)));
	const auto speed = player->getSpeed();

	// A monster does not heal a player that it targets.
	ASSERT_TRUE(heal->castSpell(createMonster(), player));
	EXPECT_EQ(health, player->getHealth());
	EXPECT_TRUE(player->getCondition(CONDITION_PARALYZE));
	EXPECT_EQ(speed, player->getSpeed());
}

TEST_F(ConditionEffectsTest, HealthWithoutAHealingSpellKeepsTheParalysis) {
	const auto monster = createHurtMonster();
	ASSERT_TRUE(monster->addCondition(createRuneParalysis()));

	const auto regeneration = create(CONDITION_REGENERATION, 60000);
	regeneration->setParameter(CONDITION_PARAM_HEALTHGAIN, 10);
	regeneration->setParameter(CONDITION_PARAM_HEALTHTICKS, 1000);
	ASSERT_TRUE(monster->addCondition(regeneration));
	monster->executeConditions(1000);
	EXPECT_EQ(60, monster->getHealth());

	// Life leech and Creature:addHealth change the health this way.
	CombatDamage damage;
	damage.primary.type = COMBAT_HEALING;
	damage.primary.value = 10;
	ASSERT_TRUE(g_game().combatChangeHealth(nullptr, monster, damage));
	EXPECT_EQ(70, monster->getHealth());

	EXPECT_TRUE(monster->getCondition(CONDITION_PARALYZE));
	EXPECT_EQ(40, monster->getSpeed());
}

TEST_F(ConditionEffectsTest, EachConditionIsFoundByTypeSourceAndSubId) {
	const auto first = create(CONDITION_SPELLCOOLDOWN, 5000, 0, 1);
	const auto second = create(CONDITION_SPELLCOOLDOWN, 5000, 0, 2);
	ASSERT_TRUE(player->addCondition(first));
	ASSERT_TRUE(player->addCondition(second));
	EXPECT_EQ(first, player->getCondition(CONDITION_SPELLCOOLDOWN));
	EXPECT_EQ(second, player->getCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_COMBAT, 2));
	EXPECT_FALSE(player->getCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_DEFAULT, 2));
	EXPECT_EQ(2u, player->getConditionsByType(CONDITION_SPELLCOOLDOWN).size());

	player->removeCondition(first);
	EXPECT_FALSE(player->hasCondition(CONDITION_SPELLCOOLDOWN, 1));
	EXPECT_TRUE(player->hasCondition(CONDITION_SPELLCOOLDOWN, 2));
	player->removeCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_COMBAT);
	EXPECT_FALSE(player->getCondition(CONDITION_SPELLCOOLDOWN));
}

TEST_F(ConditionEffectsTest, ConditionThatEndsDoesNotStopTheOthers) {
	const auto ending = create(CONDITION_SPELLCOOLDOWN, 5000, 0, 1);
	const auto staying = create(CONDITION_SPELLCOOLDOWN, 5000, 0, 2);
	ASSERT_TRUE(player->addCondition(ending));
	ASSERT_TRUE(player->addCondition(staying));
	ending->setDuration(-10);
	player->executeConditions(1000);
	EXPECT_FALSE(player->getCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_COMBAT, 1));
	EXPECT_EQ(4000, staying->getDuration());
}

TEST_F(ConditionEffectsTest, DrainBodyStageIsLimited) {
	uint32_t subId = 0;
	for (const auto &[value, expected] : std::vector<std::pair<int32_t, uint8_t>> { { 3, 3 }, { 255, 255 }, { 300, 255 } }) {
		SCOPED_TRACE(value);
		const auto condition = create(CONDITION_ATTRIBUTES, 5000, 0, ++subId);
		condition->setParameter(CONDITION_PARAM_DRAIN_BODY, value);
		ASSERT_TRUE(player->addCondition(condition));
		// The debuff is only applied when the condition is refreshed.
		ASSERT_TRUE(player->addCondition(create(CONDITION_ATTRIBUTES, 9000, 0, subId)));
		EXPECT_EQ(expected, player->getWheelOfDestinyDrainBodyDebuff());
	}

	const auto negative = create(CONDITION_ATTRIBUTES, 5000, 0, ++subId);
	negative->setParameter(CONDITION_PARAM_DRAIN_BODY, -1);
	player->setWheelOfDestinyDrainBodyDebuff(0);
	ASSERT_TRUE(player->addCondition(negative));
	ASSERT_TRUE(player->addCondition(create(CONDITION_ATTRIBUTES, 9000, 0, subId)));
	EXPECT_EQ(0, player->getWheelOfDestinyDrainBodyDebuff());
}

TEST_F(ConditionEffectsTest, AttributesWithDifferentSubIdsAddUp) {
	const auto base = player->getSkillLevel(SKILL_FISHING);
	for (const uint32_t subId : { 1, 2 }) {
		const auto condition = create(CONDITION_ATTRIBUTES, 5000, 0, subId);
		condition->setParameter(CONDITION_PARAM_SKILL_FISHING, 10);
		ASSERT_TRUE(player->addCondition(condition));
	}
	EXPECT_EQ(base + 20, player->getSkillLevel(SKILL_FISHING));
}

TEST_F(ConditionEffectsTest, ManaShieldIsAlwaysReplaced) {
	const auto condition = create(CONDITION_MANASHIELD, 9000);
	condition->setParameter(CONDITION_PARAM_MANASHIELD, 500);
	ASSERT_TRUE(player->addCondition(condition));
	EXPECT_EQ(500u, player->getManaShield());
	EXPECT_EQ(500u, player->getMaxManaShield());

	// Unlike the other conditions, a shorter one also replaces it.
	const auto weaker = create(CONDITION_MANASHIELD, 1000);
	weaker->setParameter(CONDITION_PARAM_MANASHIELD, 200);
	ASSERT_TRUE(player->addCondition(weaker));
	EXPECT_EQ(200u, player->getManaShield());
	EXPECT_EQ(1000, condition->getDuration());

	player->removeCondition(CONDITION_MANASHIELD);
	EXPECT_EQ(0u, player->getManaShield());
	EXPECT_EQ(0u, player->getMaxManaShield());
}

TEST_F(ConditionEffectsTest, SpeedIsReplacedByAnyDuration) {
	const auto base = player->getSpeed();
	const auto condition = create(CONDITION_HASTE, 9000, 40);
	ASSERT_TRUE(player->addCondition(condition));
	EXPECT_EQ(base + 40, player->getSpeed());

	ASSERT_TRUE(player->addCondition(create(CONDITION_HASTE, 1000, 25)));
	EXPECT_EQ(base + 25, player->getSpeed());
	EXPECT_EQ(1000, condition->getDuration());

	player->removeCondition(CONDITION_HASTE);
	EXPECT_EQ(base, player->getSpeed());
}

TEST_F(ConditionEffectsTest, PermanentSpeedIsOnlyReplacedByAPermanentOne) {
	const auto base = player->getSpeed();
	const auto condition = create(CONDITION_HASTE, -1, 40);
	ASSERT_TRUE(player->addCondition(condition));

	for (const int32_t duration : { 0, 5000 }) {
		player->addCondition(create(CONDITION_HASTE, duration, 25));
		EXPECT_EQ(base + 40, player->getSpeed());
		EXPECT_TRUE(condition->isPermanent());
	}

	player->addCondition(create(CONDITION_HASTE, -1, 25));
	EXPECT_EQ(base + 25, player->getSpeed());
	EXPECT_TRUE(condition->isPermanent());
}

TEST_F(ConditionEffectsTest, SpeedFormulaUsesTheBaseSpeed) {
	player->setBaseSpeed(140);
	player->setSpeed(0);
	const auto condition = create(CONDITION_HASTE, 9000);
	// 140 is 100 above the minimum speed: 100 * 2 + 10 = 210, or 70 above the base speed.
	condition->setSpeedFormula(2.0f, 10.0f, 2.0f, 10.0f);
	ASSERT_TRUE(player->addCondition(condition));
	EXPECT_EQ(210, player->getSpeed());
}

TEST_F(ConditionEffectsTest, ParalysisFormulaKeepsTheSlowestSpeed) {
	for (const uint16_t baseSpeed : { 25, 220 }) {
		const auto monster = createMonster();
		monster->setBaseSpeed(baseSpeed);
		monster->setSpeed(0);
		const auto condition = create(CONDITION_PARALYZE, 9000);
		condition->setSpeedFormula(-1.0f, 0.0f, -1.0f, 0.0f);
		ASSERT_TRUE(monster->addCondition(condition));
		EXPECT_EQ(40, monster->getSpeed());
	}
}

TEST_F(ConditionEffectsTest, LightDimsUntilTheConditionEnds) {
	const auto monster = createMonster();
	const auto condition = create(CONDITION_LIGHT, 6000, (180 << 8) | 6);
	ASSERT_TRUE(monster->addCondition(condition));
	EXPECT_EQ(6, monster->getCreatureLight().level);
	EXPECT_EQ(180, monster->getCreatureLight().color);

	// Six levels in six seconds: one level per second.
	monster->executeConditions(500);
	EXPECT_EQ(6, monster->getCreatureLight().level);
	monster->executeConditions(500);
	EXPECT_EQ(5, monster->getCreatureLight().level);

	ASSERT_TRUE(monster->addCondition(create(CONDITION_LIGHT, 9000, (90 << 8) | 9)));
	EXPECT_EQ(9, monster->getCreatureLight().level);
	EXPECT_EQ(90, monster->getCreatureLight().color);

	monster->removeCondition(CONDITION_LIGHT);
	EXPECT_EQ(0, monster->getCreatureLight().level);
}

TEST_F(ConditionEffectsTest, LightOfAnItemDoesNotChangeTheOneOfTheCondition) {
	auto &types = Item::items.getItems();
	const auto typesBefore = types.size();
	types.resize(std::max<size_t>(typesBefore, 2));
	const auto lightBefore = types[1].lightLevel;
	types[1].lightLevel = 10;

	std::static_pointer_cast<Cylinder>(player)->internalAddThing(CONST_SLOT_AMMO, std::make_shared<Item>(1));
	player->updateState();
	ASSERT_TRUE(player->addCondition(create(CONDITION_LIGHT, 6000, (180 << 8) | 6)));
	EXPECT_EQ(10, player->getCreatureLight().level);
	player->executeConditions(1000);

	// Without the light of the item, the one of the condition is seen again, one level lower.
	types[1].lightLevel = 0;
	player->updateState();
	EXPECT_EQ(5, player->getCreatureLight().level);
	EXPECT_EQ(180, player->getCreatureLight().color);

	types[1].lightLevel = lightBefore;
	player.reset();
	types.resize(typesBefore);
}

TEST_F(ConditionEffectsTest, LightWithoutLevelStarts) {
	const auto monster = createMonster();
	const auto condition = create(CONDITION_LIGHT, 6000);
	ASSERT_TRUE(monster->addCondition(condition));
	EXPECT_EQ(0, monster->getCreatureLight().level);
	monster->executeConditions(6000);
	EXPECT_EQ(0, monster->getCreatureLight().level);
}

TEST_F(ConditionEffectsTest, PermanentLightDoesNotDim) {
	const auto monster = createMonster();
	const auto condition = create(CONDITION_LIGHT, -1, (180 << 8) | 6);
	ASSERT_TRUE(monster->addCondition(condition));
	for (int i = 0; i < 10; ++i) {
		monster->executeConditions(1000);
	}
	EXPECT_EQ(6, monster->getCreatureLight().level);

	// The same is valid when a permanent light replaces one that ends.
	monster->removeCondition(CONDITION_LIGHT);
	const auto refreshed = create(CONDITION_LIGHT, 6000, (180 << 8) | 6);
	ASSERT_TRUE(monster->addCondition(refreshed));
	ASSERT_TRUE(monster->addCondition(create(CONDITION_LIGHT, -1, (90 << 8) | 9)));
	for (int i = 0; i < 10; ++i) {
		monster->executeConditions(1000);
	}
	EXPECT_EQ(9, monster->getCreatureLight().level);
}

TEST_F(ConditionEffectsTest, RegenerationHealsAfterItsInterval) {
	const auto monster = createMonster();
	const auto health = monster->getHealth();
	monster->changeHealth(-50);
	ASSERT_EQ(health - 50, monster->getHealth());

	const auto condition = create(CONDITION_REGENERATION, 60000);
	condition->setParameter(CONDITION_PARAM_HEALTHGAIN, 10);
	condition->setParameter(CONDITION_PARAM_HEALTHTICKS, 2000);
	ASSERT_TRUE(monster->addCondition(condition));
	monster->executeConditions(1000);
	EXPECT_EQ(health - 50, monster->getHealth());
	monster->executeConditions(1000);
	EXPECT_EQ(health - 40, monster->getHealth());

	const auto stronger = create(CONDITION_REGENERATION, 90000);
	stronger->setParameter(CONDITION_PARAM_HEALTHGAIN, 20);
	stronger->setParameter(CONDITION_PARAM_HEALTHTICKS, 1000);
	ASSERT_TRUE(monster->addCondition(stronger));
	monster->executeConditions(1000);
	EXPECT_EQ(health - 20, monster->getHealth());
}

TEST_F(ConditionEffectsTest, DoubledRegenerationStopsAtTheLimit) {
	auto* container = DI::getTestContainer();
	if (!container) {
		GTEST_SKIP() << "Another test released the test container.";
	}
	KVMemory::install(*container);

	// The sixth day of the streak doubles both gains in a protection zone.
	player->setGUID(4237);
	player->kv()->scoped("daily-reward")->set("streak", 6);
	tile->setFlag(TILESTATE_PROTECTIONZONE);

	const auto space = create(CONDITION_ATTRIBUTES, -1);
	space->setParameter(CONDITION_PARAM_STAT_MAXHITPOINTS, 1000);
	space->setParameter(CONDITION_PARAM_STAT_MAXMANAPOINTS, 1000);
	ASSERT_TRUE(player->addCondition(space));

	const auto regenerate = [this](int32_t gain) {
		player->changeHealth(500 - player->getHealth());
		player->changeMana(500 - static_cast<int32_t>(player->getMana()));
		const auto condition = create(CONDITION_REGENERATION, 60000);
		condition->setParameter(CONDITION_PARAM_HEALTHGAIN, gain);
		condition->setParameter(CONDITION_PARAM_HEALTHTICKS, 1000);
		condition->setParameter(CONDITION_PARAM_MANAGAIN, gain);
		condition->setParameter(CONDITION_PARAM_MANATICKS, 1000);
		EXPECT_TRUE(player->addCondition(condition));
		player->executeConditions(1000);
		player->removeCondition(CONDITION_REGENERATION);
	};

	regenerate(10);
	EXPECT_EQ(520, player->getHealth());
	EXPECT_EQ(520u, player->getMana());

	// The double of the first one still fits, and the double of the second one does not.
	for (const int32_t gain : { 1073741823, 1073741824 }) {
		regenerate(gain);
		EXPECT_EQ(player->getMaxHealth(), player->getHealth()) << gain;
		EXPECT_EQ(player->getMaxMana(), player->getMana()) << gain;
	}

	// A negative gain is a loss, and it is doubled too.
	regenerate(-1);
	EXPECT_EQ(498, player->getHealth());
	EXPECT_EQ(498u, player->getMana());
}

TEST_F(ConditionEffectsTest, SoulIsGainedAfterItsInterval) {
	const auto soul = player->getSoul();
	const auto condition = create(CONDITION_SOUL, 60000);
	condition->setParameter(CONDITION_PARAM_SOULGAIN, 1);
	condition->setParameter(CONDITION_PARAM_SOULTICKS, 2000);
	ASSERT_TRUE(player->addCondition(condition));
	player->executeConditions(1000);
	EXPECT_EQ(soul, player->getSoul());
	player->executeConditions(1000);
	EXPECT_LT(soul, player->getSoul());
}

TEST_F(ConditionEffectsTest, DamageHitsAfterEachInterval) {
	const auto monster = createMonster();
	const auto health = monster->getHealth();
	const auto condition = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
	condition->setParameter(CONDITION_PARAM_DELAYED, 1);
	condition->addDamage(1, 2000, -10);
	condition->addDamage(1, 1000, -5);
	// This one only keeps the condition until the last check.
	condition->addDamage(1, 60000, -1);
	ASSERT_TRUE(monster->addCondition(condition));
	EXPECT_EQ(health, monster->getHealth());

	monster->executeConditions(1000);
	EXPECT_EQ(health, monster->getHealth());
	monster->executeConditions(1000);
	EXPECT_EQ(health - 10, monster->getHealth());
	monster->executeConditions(1000);
	EXPECT_EQ(health - 15, monster->getHealth());
	EXPECT_EQ(60000, condition->getDuration());
	EXPECT_EQ(1, condition->getTotalDamage());
}

TEST_F(ConditionEffectsTest, DamageWithoutDelayHitsAtTheStart) {
	const auto monster = createMonster();
	const auto health = monster->getHealth();
	const auto condition = Condition::createDamage(CONDITION_ENERGY, CONDITIONID_COMBAT);
	condition->addDamage(2, 2000, -10);
	ASSERT_TRUE(monster->addCondition(condition));
	EXPECT_EQ(health - 10, monster->getHealth());
	EXPECT_EQ(10, condition->getTotalDamage());
}

TEST_F(ConditionEffectsTest, OutfitIsAppliedAndRestored) {
	const auto monster = createMonster();
	const auto original = monster->getCurrentOutfit().lookType;
	Outfit_t outfit;
	outfit.lookTypeEx = 3031;
	const auto condition = create(CONDITION_OUTFIT, 5000);
	condition->setLook(outfit);
	ASSERT_TRUE(monster->addCondition(condition));
	EXPECT_EQ(3031, monster->getCurrentOutfit().lookTypeEx);

	// An empty outfit refreshes the time and keeps the current one.
	ASSERT_TRUE(monster->addCondition(create(CONDITION_OUTFIT, 8000)));
	EXPECT_EQ(8000, condition->getDuration());
	EXPECT_EQ(3031, monster->getCurrentOutfit().lookTypeEx);

	outfit.lookTypeEx = 3035;
	const auto other = create(CONDITION_OUTFIT, 9000);
	other->setLook(outfit);
	ASSERT_TRUE(monster->addCondition(other));
	EXPECT_EQ(3035, monster->getCurrentOutfit().lookTypeEx);

	monster->removeCondition(CONDITION_OUTFIT);
	EXPECT_EQ(0, monster->getCurrentOutfit().lookTypeEx);
	EXPECT_EQ(original, monster->getCurrentOutfit().lookType);
}

TEST_F(ConditionEffectsTest, NewerOutfitStaysWhenTheStartAddsAnEqualOne) {
	const auto monster = createMonster();
	const auto original = monster->getCurrentOutfit().lookType;
	const auto newer = createOutfit(3035);

	OnceScript script;
	bool ran = false;
	script.action = [&] { ran = monster->addCondition(newer); };
	const bool added = addWithOutfitEvent(monster, createOutfit(3031), script);

	EXPECT_TRUE(ran);
	EXPECT_TRUE(added);
	EXPECT_EQ(1u, monster->getConditionsByType(CONDITION_OUTFIT).size());
	EXPECT_EQ(newer, monster->getCondition(CONDITION_OUTFIT));
	EXPECT_EQ(3035, monster->getCurrentOutfit().lookTypeEx);

	monster->removeCondition(CONDITION_OUTFIT);
	EXPECT_EQ(0, monster->getCurrentOutfit().lookTypeEx);
	EXPECT_EQ(original, monster->getCurrentOutfit().lookType);
}

TEST_F(ConditionEffectsTest, NewerOutfitStaysWhenTheStartIsCancelled) {
	const auto monster = createMonster();
	const auto newer = createOutfit(3035);

	OnceScript script;
	bool ran = false;
	script.action = [&] {
		monster->removeCondition(CONDITION_OUTFIT);
		ran = monster->addCondition(newer);
	};
	const bool added = addWithOutfitEvent(monster, createOutfit(3031), script);

	EXPECT_TRUE(ran);
	EXPECT_FALSE(added);
	EXPECT_EQ(newer, monster->getCondition(CONDITION_OUTFIT));
	EXPECT_EQ(3035, monster->getCurrentOutfit().lookTypeEx);
}

TEST_F(ConditionEffectsTest, OutfitRemovedWhileItIsRestoredDoesNotStay) {
	const auto monster = createMonster();
	const auto original = monster->getCurrentOutfit().lookType;

	OnceScript script;
	bool removed = false;
	const auto removeNewer = [&] {
		monster->removeCondition(CONDITION_OUTFIT);
		removed = true;
	};
	script.action = [&] {
		EXPECT_TRUE(monster->addCondition(createOutfit(3035)));
		// The next event is the end of the older condition. The one after it restores the newer.
		script.action = [&] { script.action = removeNewer; };
	};
	addWithOutfitEvent(monster, createOutfit(3031), script);

	EXPECT_TRUE(removed);
	EXPECT_FALSE(monster->getCondition(CONDITION_OUTFIT));
	EXPECT_EQ(0, monster->getCurrentOutfit().lookTypeEx);
	EXPECT_EQ(original, monster->getCurrentOutfit().lookType);
}

TEST_F(ConditionEffectsTest, OutfitRemovedWhileItIsRefreshedDoesNotStay) {
	const auto monster = createMonster();
	const auto original = monster->getCurrentOutfit().lookType;
	ASSERT_TRUE(monster->addCondition(createOutfit(3031)));

	OnceScript script;
	script.action = [&] { monster->removeCondition(CONDITION_OUTFIT); };
	addWithOutfitEvent(monster, createOutfit(3035), script);

	EXPECT_FALSE(monster->getCondition(CONDITION_OUTFIT));
	EXPECT_EQ(0, monster->getCurrentOutfit().lookTypeEx);
	EXPECT_EQ(original, monster->getCurrentOutfit().lookType);
}

TEST_F(ConditionEffectsTest, NewestOutfitReturnsWhenTheStartIsCancelled) {
	const auto monster = createMonster();

	OnceScript script;
	script.action = [&] {
		monster->removeCondition(CONDITION_OUTFIT);
		EXPECT_TRUE(monster->addCondition(createOutfit(3035, 1)));
		EXPECT_TRUE(monster->addCondition(createOutfit(3043, 2)));
	};
	EXPECT_FALSE(addWithOutfitEvent(monster, createOutfit(3031), script));

	EXPECT_EQ(2u, monster->getConditionsByType(CONDITION_OUTFIT).size());
	EXPECT_EQ(3043, monster->getCurrentOutfit().lookTypeEx);
}

TEST_F(ConditionEffectsTest, OutfitAddedWhileTheDefaultReturnsStays) {
	const auto monster = createMonster();
	ASSERT_TRUE(monster->addCondition(createOutfit(3031)));

	OnceScript script;
	const auto addAnother = [&] { EXPECT_TRUE(monster->addCondition(createOutfit(3043, 1))); };
	script.action = [&] {
		// The next event is the end of the removed condition. The one after it brings the default look.
		script.action = [&] { script.action = addAnother; };
		monster->removeCondition(CONDITION_OUTFIT);
	};
	addWithOutfitEvent(monster, createOutfit(3035), script);

	EXPECT_EQ(1u, monster->getConditionsByType(CONDITION_OUTFIT).size());
	EXPECT_EQ(3043, monster->getCurrentOutfit().lookTypeEx);
}

TEST_F(ConditionEffectsTest, MonsterOutfitCanReturnToAPreviousOne) {
	const std::vector<std::pair<std::string, uint16_t>> monsterItems { { "condition outfit a", 3031 }, { "condition outfit b", 3035 } };
	for (const auto &[name, itemId] : monsterItems) {
		const auto monsterType = std::make_shared<MonsterType>(name);
		monsterType->info.outfit.lookTypeEx = itemId;
		g_monsters().monsters[name] = monsterType;
	}

	const auto monster = createMonster();
	int32_t ticks = 5000;
	const auto wear = [&](const std::string &monsterName, uint16_t itemId = 0) {
		const auto condition = create(CONDITION_OUTFIT, ticks += 1000);
		condition->setMonsterLook(monsterName);
		Outfit_t outfit;
		outfit.lookTypeEx = itemId;
		condition->setLook(outfit);
		EXPECT_TRUE(monster->addCondition(condition));
		return monster->getCurrentOutfit().lookTypeEx;
	};
	EXPECT_EQ(3031, wear("condition outfit a"));
	EXPECT_EQ(3035, wear("condition outfit b"));
	EXPECT_EQ(3031, wear("condition outfit a"));
	EXPECT_EQ(3031, wear("condition outfit a"));

	// An outfit without a monster is also replaced by the previous monster.
	EXPECT_EQ(3043, wear("", 3043));
	EXPECT_EQ(3031, wear("condition outfit a"));

	// A monster that does not exist keeps the current outfit and duration.
	const auto current = monster->getCondition(CONDITION_OUTFIT);
	const auto currentTicks = current->getDuration();
	const auto currentEndTime = current->getEndTime();
	EXPECT_EQ(3031, wear("missing condition monster"));
	EXPECT_EQ(currentTicks, current->getDuration());
	EXPECT_EQ(currentEndTime, current->getEndTime());
	EXPECT_EQ(3035, wear("condition outfit b"));

	for (const auto &[name, itemId] : monsterItems) {
		g_monsters().monsters.erase(name);
	}
}

TEST_F(ConditionEffectsTest, UnregisteredMonsterOutfitIsBlocked) {
	const std::string monsterName = "unregistered condition outfit";
	const auto monsterType = std::make_shared<MonsterType>(monsterName);
	monsterType->info.outfit.lookType = 65000;
	g_monsters().monsters[monsterName] = monsterType;
	ASSERT_FALSE(g_game().isLookTypeRegistered(monsterType->info.outfit.lookType));

	const auto createUnregistered = [&monsterName] {
		const auto condition = create(CONDITION_OUTFIT, 9000);
		condition->setMonsterLook(monsterName);
		return condition;
	};
	EXPECT_FALSE(createMonster()->addCondition(createUnregistered()));

	const auto monster = createMonster();
	Outfit_t outfit;
	outfit.lookTypeEx = 3031;
	const auto condition = create(CONDITION_OUTFIT, 5000);
	condition->setLook(outfit);
	ASSERT_TRUE(monster->addCondition(condition));
	monster->addCondition(createUnregistered());
	EXPECT_EQ(3031, monster->getCurrentOutfit().lookTypeEx);
	EXPECT_EQ(5000, condition->getDuration());

	g_monsters().monsters.erase(monsterName);
}

TEST_F(ConditionEffectsTest, UnknownMonsterOutfitDoesNotStart) {
	const auto condition = create(CONDITION_OUTFIT, 5000);
	condition->setMonsterLook("missing condition monster");
	EXPECT_FALSE(createMonster()->addCondition(condition));
}

TEST_F(ConditionEffectsTest, RefreshBlocksAnUnregisteredOutfit) {
	constexpr uint16_t unregisteredLookType = 65000;
	ASSERT_TRUE(g_configManager().getBoolean(WARN_UNSAFE_SCRIPTS));
	ASSERT_FALSE(g_game().isLookTypeRegistered(unregisteredLookType));

	const auto monster = createMonster();
	Outfit_t outfit;
	outfit.lookTypeEx = 3031;
	const auto condition = create(CONDITION_OUTFIT, 5000);
	condition->setLook(outfit);
	ASSERT_TRUE(monster->addCondition(condition));

	Outfit_t unregistered;
	unregistered.lookType = unregisteredLookType;
	const auto refresh = create(CONDITION_OUTFIT, 9000);
	refresh->setLook(unregistered);
	monster->addCondition(refresh);
	EXPECT_EQ(3031, monster->getCurrentOutfit().lookTypeEx);
	EXPECT_EQ(0, monster->getCurrentOutfit().lookType);
	EXPECT_EQ(5000, condition->getDuration());
}

TEST_F(ConditionEffectsTest, InvisibleLastsWhileTheConditionExists) {
	ASSERT_TRUE(player->addCondition(create(CONDITION_INVISIBLE, 5000)));
	EXPECT_TRUE(player->isInvisible());
	player->removeCondition(CONDITION_INVISIBLE);
	EXPECT_FALSE(player->isInvisible());
}

TEST_F(ConditionEffectsTest, SereneAndCooldownsRunWithoutAClient) {
	for (const auto type : { CONDITION_SERENE, CONDITION_SPELLCOOLDOWN, CONDITION_SPELLGROUPCOOLDOWN }) {
		SCOPED_TRACE(static_cast<int>(type));
		ASSERT_TRUE(player->addCondition(create(type, 2000, 0, 1)));
		ASSERT_TRUE(player->addCondition(create(type, 5000, 0, 1)));
		const auto condition = player->getCondition(type, CONDITIONID_COMBAT, 1);
		ASSERT_TRUE(condition);
		EXPECT_EQ(5000, condition->getDuration());
		player->removeCondition(type);
		EXPECT_FALSE(player->hasCondition(type, 1));
	}
}

TEST_F(ConditionEffectsTest, ExpiredConditionIsRemovedAndUndone) {
	const auto base = player->getSpeed();
	const auto condition = create(CONDITION_HASTE, 9000, 40);
	ASSERT_TRUE(player->addCondition(condition));
	condition->setDuration(-10);
	player->executeConditions(1000);
	EXPECT_FALSE(player->getCondition(CONDITION_HASTE));
	EXPECT_EQ(base, player->getSpeed());
}

TEST_F(ConditionEffectsTest, CleanseRemovesEveryLevelOfHexAndProtectsFromAll) {
	ASSERT_TRUE(player->addCondition(create(CONDITION_LESSERHEX, 5000)));
	ASSERT_TRUE(player->addCondition(create(CONDITION_INTENSEHEX, 5000)));
	ASSERT_TRUE(player->addCondition(create(CONDITION_ROOTED, 5000)));
	EXPECT_EQ(2u, cleansable().size());

	PlayerConditions(*player).cleanse(CONDITION_LESSERHEX);
	const auto left = cleansable();
	ASSERT_EQ(1u, left.size());
	EXPECT_EQ(CONDITION_ROOTED, left.front()->getType());
	EXPECT_TRUE(player->isImmuneCleanse(CONDITION_LESSERHEX));
	EXPECT_TRUE(player->isImmuneCleanse(CONDITION_INTENSEHEX));
	EXPECT_TRUE(player->isImmuneCleanse(CONDITION_GREATERHEX));
	EXPECT_FALSE(player->isImmuneCleanse(CONDITION_ROOTED));
}

TEST_F(ConditionEffectsTest, CleanseIgnoresSuppressedConditions) {
	ASSERT_TRUE(player->addCondition(create(CONDITION_ROOTED, 5000)));
	Abilities abilities;
	abilities.conditionSuppressions[CONDITION_ROOTED] = CONDITION_ROOTED;
	const PlayerConditions conditions(*player);
	conditions.startItemCare(CONDITIONID_RING, abilities);
	EXPECT_TRUE(cleansable().empty());

	conditions.endItemCare(abilities);
	EXPECT_EQ(1u, cleansable().size());
}
