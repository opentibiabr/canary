/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lua/functions/core/game/global_functions.hpp"
#include "lua/functions/creatures/creature_functions.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <memory>

	#include <gtest/gtest.h>
#endif

// Game.getOfflinePlayer gives a player that is not in the world, so it has no tile.
class CombatTargetWithoutTileTest : public ::testing::Test {
protected:
	void SetUp() override {
		m_originalWorkingDirectory = std::filesystem::current_path();
		m_originalConfigFile = g_configManager().getConfigFileLua();
		std::filesystem::current_path(TESTS_SOURCE_DIR);
		(void)g_configManager().setConfigFileLua("config.lua.dist");
		ASSERT_TRUE(g_configManager().reload());
		ASSERT_TRUE(g_vocations().reload());
		UPDATE_OTSYS_TIME();

		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The player creates an inbox, which needs an item type.
			items.emplace_back();
		}

		m_tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
		m_monster = std::make_shared<Monster>(std::make_shared<MonsterType>("combat attacker"));
		m_monster->setParent(m_tile);
		m_offlinePlayer = createPlayer();
		m_offlinePlayer->setVarStats(STAT_MAXMANAPOINTS, 500);
		m_offlinePlayer->changeMana(500);
		m_health = m_offlinePlayer->getHealth();
		m_mana = m_offlinePlayer->getMana();
		ASSERT_EQ(500U, m_mana);
		ASSERT_EQ(nullptr, m_offlinePlayer->getTile());
	}

	void TearDown() override {
		m_offlinePlayer.reset();
		m_monster.reset();
		Item::items.getItems().resize(m_originalItemCount);
		(void)g_configManager().setConfigFileLua(m_originalConfigFile);
		std::filesystem::current_path(m_originalWorkingDirectory);
	}

	static std::shared_ptr<Player> createPlayer() {
		const auto player = std::make_shared<Player>();
		player->setGroup(std::make_shared<Group>());
		EXPECT_TRUE(player->setVocation(1));
		return player;
	}

	static std::shared_ptr<Condition> createCondition(ConditionType_t type) {
		return Condition::create(type, { .source = CONDITIONID_COMBAT, .duration = 10000 });
	}

	static CombatDamage createDamage(CombatType_t type, int32_t value) {
		CombatDamage damage;
		damage.origin = ORIGIN_SPELL;
		damage.primary.type = type;
		damage.primary.value = value;
		return damage;
	}

	// An attack that also makes the target drunk.
	static CombatParams createAttack(CombatType_t type) {
		CombatParams params;
		params.combatType = type;
		params.impactEffect = CONST_ME_POFF;
		params.conditionList.push_back(createCondition(CONDITION_DRUNK));
		return params;
	}

	[[nodiscard]] const std::shared_ptr<DynamicTile> &tile() const {
		return m_tile;
	}

	[[nodiscard]] const std::shared_ptr<Monster> &monster() const {
		return m_monster;
	}

	[[nodiscard]] const std::shared_ptr<Player> &offlinePlayer() const {
		return m_offlinePlayer;
	}

	void expectUntouched() const {
		EXPECT_EQ(m_health, m_offlinePlayer->getHealth());
		EXPECT_EQ(m_mana, m_offlinePlayer->getMana());
		EXPECT_FALSE(m_offlinePlayer->hasCondition(CONDITION_DRUNK));
	}

private:
	std::shared_ptr<DynamicTile> m_tile;
	std::shared_ptr<Monster> m_monster;
	std::shared_ptr<Player> m_offlinePlayer;
	int32_t m_health = 0;
	uint32_t m_mana = 0;
	std::filesystem::path m_originalWorkingDirectory;
	std::string m_originalConfigFile;
	size_t m_originalItemCount = 0;
};

TEST_F(CombatTargetWithoutTileTest, OnlyAggressiveCombatIsRefused) {
	EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, Combat::canDoCombat(monster(), offlinePlayer(), true));
	EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, Combat::canDoCombat(nullptr, offlinePlayer(), true));
	EXPECT_EQ(RETURNVALUE_NOERROR, Combat::canDoCombat(monster(), offlinePlayer(), false));

	// The tile is what allows the attack.
	offlinePlayer()->setParent(tile());
	EXPECT_NE(RETURNVALUE_NOTPOSSIBLE, Combat::canDoCombat(monster(), offlinePlayer(), true));
}

TEST_F(CombatTargetWithoutTileTest, AttacksDoNothing) {
	for (const auto &attacker : { std::shared_ptr<Creature>(monster()), std::shared_ptr<Creature>() }) {
		auto fire = createDamage(COMBAT_FIREDAMAGE, -100);
		Combat::doCombatHealth(attacker, offlinePlayer(), fire, createAttack(COMBAT_FIREDAMAGE));
		expectUntouched();

		auto manaDrain = createDamage(COMBAT_MANADRAIN, -100);
		Combat::doCombatMana(attacker, offlinePlayer(), manaDrain, createAttack(COMBAT_MANADRAIN));
		expectUntouched();

		Combat::doCombatCondition(attacker, offlinePlayer(), createAttack(COMBAT_NONE));
		expectUntouched();
	}
}

TEST_F(CombatTargetWithoutTileTest, AggressiveDispelKeepsTheCondition) {
	ASSERT_TRUE(offlinePlayer()->addCondition(createCondition(CONDITION_DRUNK)));

	CombatParams params;
	params.dispelType = CONDITION_DRUNK;
	Combat::doCombatDispel(monster(), offlinePlayer(), params);
	EXPECT_TRUE(offlinePlayer()->hasCondition(CONDITION_DRUNK));
}

TEST_F(CombatTargetWithoutTileTest, DamageConditionDoesNotStart) {
	const auto health = offlinePlayer()->getHealth();
	const auto condition = createCondition(CONDITION_FIRE);
	ASSERT_TRUE(condition->setParameter(CONDITION_PARAM_PERIODICDAMAGE, -10));

	EXPECT_FALSE(offlinePlayer()->addCondition(condition));
	EXPECT_FALSE(offlinePlayer()->hasCondition(CONDITION_FIRE));
	EXPECT_EQ(health, offlinePlayer()->getHealth());
}

TEST_F(CombatTargetWithoutTileTest, HealingStillWorks) {
	const auto health = offlinePlayer()->getHealth();
	offlinePlayer()->changeHealth(-50);
	ASSERT_EQ(health - 50, offlinePlayer()->getHealth());

	CombatParams params;
	params.combatType = COMBAT_HEALING;
	params.aggressive = false;
	auto healing = createDamage(COMBAT_HEALING, 20);
	Combat::doCombatHealth(nullptr, offlinePlayer(), healing, params);
	EXPECT_EQ(health - 30, offlinePlayer()->getHealth());
}

TEST_F(CombatTargetWithoutTileTest, EffectsNeedATile) {
	Combat combat;
	ASSERT_TRUE(combat.setParam(COMBAT_PARAM_AGGRESSIVE, 0));
	ASSERT_TRUE(combat.setParam(COMBAT_PARAM_EFFECT, CONST_ME_POFF));
	ASSERT_TRUE(combat.setParam(COMBAT_PARAM_CREATEITEM, ITEM_MAGICWALL));
	EXPECT_TRUE(combat.doCombat(monster(), offlinePlayer()));
	EXPECT_TRUE(combat.doCombat(nullptr, offlinePlayer()));
	expectUntouched();
}

TEST_F(CombatTargetWithoutTileTest, TheSameAttackHurtsAPlayerInTheWorld) {
	const auto player = createPlayer();
	player->setParent(tile());
	const auto health = player->getHealth();

	auto fire = createDamage(COMBAT_FIREDAMAGE, -100);
	Combat::doCombatHealth(nullptr, player, fire, createAttack(COMBAT_FIREDAMAGE));
	EXPECT_LT(player->getHealth(), health);
	EXPECT_TRUE(player->hasCondition(CONDITION_DRUNK));
}

TEST_F(CombatTargetWithoutTileTest, ScriptCanAttackAnOfflinePlayer) {
	const std::unique_ptr<lua_State, decltype(&lua_close)> state(luaL_newstate(), &lua_close);
	auto* L = state.get();
	luaL_openlibs(L);
	CreatureFunctions::init(L);
	GlobalFunctions::init(L);
	Lua::pushSharedUserdata<Player>(L, offlinePlayer());
	lua_setglobal(L, "offlinePlayer");

	// The same answer as for a target in a protection zone.
	const auto code = fmt::format("return doTargetCombatHealth(0, offlinePlayer, {}, -100, -100)", static_cast<int>(COMBAT_FIREDAMAGE));
	ASSERT_EQ(0, luaL_dostring(L, code.c_str())) << lua_tostring(L, -1);
	EXPECT_TRUE(Lua::getBoolean(L, -1));
	expectUntouched();
}

TEST_F(CombatTargetWithoutTileTest, ScriptCanRemoveAnOfflinePlayer) {
	const std::unique_ptr<lua_State, decltype(&lua_close)> state(luaL_newstate(), &lua_close);
	auto* L = state.get();
	luaL_openlibs(L);
	CreatureFunctions::init(L);

	// The same character can log in after the script loaded its offline copy.
	const auto online = createPlayer();
	online->setName("Offline Removal");
	online->setGUID(1);
	online->setID();
	offlinePlayer()->setName(online->getName());
	offlinePlayer()->setGUID(online->getGUID());
	g_game().addPlayer(online);

	Lua::pushSharedUserdata<Player>(L, offlinePlayer());
	lua_setglobal(L, "offlinePlayer");

	EXPECT_EQ(0, luaL_dostring(L, "return offlinePlayer:remove()")) << lua_tostring(L, -1);
	EXPECT_TRUE(Lua::getBoolean(L, -1));
	EXPECT_FALSE(g_game().removeCreature(offlinePlayer()));
	EXPECT_FALSE(offlinePlayer()->isRemoved());
	EXPECT_EQ(online, g_game().getPlayerByName(online->getName()));

	g_game().removePlayer(online);
}
