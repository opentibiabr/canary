/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lua/creature/creatureevent.hpp"
#include "lua/functions/events/creature_event_functions.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "lua/scripts/luascript.hpp"
#include "lua/scripts/scripts.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <filesystem>
	#include <memory>
	#include <string>
	#include <vector>

	#include <fmt/format.h>
	#include <gtest/gtest.h>
#endif

namespace {
	constexpr int32_t PRIMARY = 40;
	constexpr int32_t SECONDARY = 20;

	// The buffs of a hit, and what is left of each part when each buff counts once.
	struct BuffCase {
		int32_t dealt;
		int32_t received;
		int32_t primary;
		int32_t secondary;
	};

	constexpr std::array BUFF_CASES = {
		BuffCase { 100, 100, 40, 20 },
		BuffCase { 50, 100, 20, 10 },
		BuffCase { 100, 150, 60, 30 },
		BuffCase { 50, 150, 30, 15 },
	};

	void setDamageBuffs(const std::shared_ptr<Creature> &attacker, const std::shared_ptr<Creature> &target, int32_t dealt, int32_t received) {
		attacker->setBuff(BUFF_DAMAGEDEALT, dealt - 100);
		target->setBuff(BUFF_DAMAGERECEIVED, received - 100);
	}
}

// Hits creatures that are not in the map. Every hit must get the damage dealt buff of the attacker and the damage
// received buff of the target exactly once, whatever the target is and with or without a health change event.
class DamageBuffsTest : public ::testing::Test {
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

		auto &scripts = g_scripts().getScriptInterface();
		ASSERT_TRUE(scripts.initState());
		m_lua = scripts.getLuaState();
		luaL_openlibs(m_lua);
		CreatureEventFunctions::init(m_lua);
		Lua::registerClass(m_lua, "Player", "");
		Lua::registerMetaMethod(m_lua, "Player", "__gc", Lua::luaSharedPtrGarbageCollection<Player>);
		Lua::registerClass(m_lua, "Monster", "");
		Lua::registerMetaMethod(m_lua, "Monster", "__gc", Lua::luaGarbageCollection);
		// Returns what it receives, as an event that only watches does.
		const std::string event = "seen = '' local event = CreatureEvent('watchHealth') event:type('healthchange') "
								  "event:onHealthChange(function(creature, attacker, primaryDamage, primaryType, secondaryDamage, secondaryType) "
								  "seen = seen .. primaryDamage .. ' ' .. secondaryDamage .. ';' "
								  "return primaryDamage, primaryType, secondaryDamage, secondaryType end) event:register()";
		ASSERT_EQ(0, luaL_dostring(m_lua, event.c_str())) << lua_tostring(m_lua, -1);

		m_tile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	}

	void TearDown() override {
		g_creatureEvents().clear();
		for (const auto &player : m_players) {
			g_game().removePlayer(player);
		}
		m_players.clear();
		lua_gc(m_lua, LUA_GCCOLLECT, 0);
		Item::items.getItems().resize(m_originalItemCount);
		(void)g_configManager().setConfigFileLua(m_originalConfigFile);
		std::filesystem::current_path(m_originalWorkingDirectory);
	}

	[[nodiscard]] std::shared_ptr<Monster> createMonster(int32_t reflectPercent = 0) const {
		const auto type = std::make_shared<MonsterType>("Damage Buffs");
		type->info.health = 10000;
		type->info.healthMax = 10000;
		// No charm of a player points to this race.
		type->info.raceid = 65000;
		if (reflectPercent != 0) {
			type->info.reflectMap[COMBAT_LIFEDRAIN] = reflectPercent;
		}
		const auto monster = std::make_shared<Monster>(type);
		monster->setID();
		monster->setParent(m_tile);
		return monster;
	}

	std::shared_ptr<Player> createPlayer() {
		const auto guid = static_cast<uint32_t>(m_players.size()) + 1;
		const auto player = std::make_shared<Player>(nullptr);
		player->setName(fmt::format("Buffs {}", guid));
		player->setGUID(guid);
		player->setID();
		player->setGroup(std::make_shared<Group>());
		EXPECT_TRUE(player->setVocation(1));
		player->setParent(m_tile);
		g_game().addPlayer(player);
		m_players.push_back(player);
		return player;
	}

	std::shared_ptr<Creature> createTarget(bool isPlayer, bool hasEvent) {
		std::shared_ptr<Creature> target;
		if (isPlayer) {
			target = createPlayer();
		} else {
			target = createMonster();
		}
		if (hasEvent) {
			EXPECT_TRUE(target->registerCreatureEvent("watchHealth"));
		}
		return target;
	}

	// Life drain does not have the reduction by mitigation, so only the buffs change the amounts.
	static CombatDamage createDamage(CombatOrigin origin, CombatType_t primaryType = COMBAT_LIFEDRAIN) {
		CombatDamage damage;
		damage.origin = origin;
		damage.primary.type = primaryType;
		damage.primary.value = -PRIMARY;
		damage.secondary.type = COMBAT_LIFEDRAIN;
		damage.secondary.value = -SECONDARY;
		return damage;
	}

	// The two steps of every hit, in the order that Combat and the conditions use.
	static void hit(const std::shared_ptr<Creature> &attacker, const std::shared_ptr<Creature> &target, CombatDamage &damage) {
		ASSERT_FALSE(g_game().combatBlockHit(damage, attacker, target, false, false, false));
		ASSERT_TRUE(g_game().combatChangeHealth(attacker, target, damage));
	}

	void expectBuffsOnce(CombatOrigin origin, CombatType_t primaryType = COMBAT_LIFEDRAIN, bool extension = false) {
		for (const bool isPlayer : { false, true }) {
			for (const bool hasEvent : { false, true }) {
				for (const auto &buffs : BUFF_CASES) {
					SCOPED_TRACE(fmt::format("player target {}, event {}, dealt {}, received {}", isPlayer, hasEvent, buffs.dealt, buffs.received));
					const auto attacker = createMonster();
					const auto target = createTarget(isPlayer, hasEvent);
					setDamageBuffs(attacker, target, buffs.dealt, buffs.received);
					auto damage = createDamage(origin, primaryType);
					damage.extension = extension;
					const auto health = target->getHealth();

					hit(attacker, target, damage);

					EXPECT_EQ(buffs.primary, damage.primary.value);
					EXPECT_EQ(buffs.secondary, damage.secondary.value);
					EXPECT_EQ(buffs.primary + buffs.secondary, health - target->getHealth());
					// The event does not run for a hit without an origin.
					const bool runsEvent = hasEvent && origin != ORIGIN_NONE;
					EXPECT_EQ(runsEvent ? fmt::format("{} {};", buffs.primary, buffs.secondary) : "", takeSeen());
				}
			}
		}
	}

	// The amounts that the event received since the last call.
	[[nodiscard]] std::string takeSeen() const {
		lua_getglobal(m_lua, "seen");
		std::string seen = Lua::popString(m_lua);
		lua_pushliteral(m_lua, "");
		lua_setglobal(m_lua, "seen");
		return seen;
	}

private:
	std::shared_ptr<DynamicTile> m_tile;
	std::vector<std::shared_ptr<Player>> m_players;
	lua_State* m_lua = nullptr;
	std::filesystem::path m_originalWorkingDirectory;
	std::string m_originalConfigFile;
	size_t m_originalItemCount = 0;
};

TEST_F(DamageBuffsTest, ASpellGetsEachBuffOnce) {
	expectBuffsOnce(ORIGIN_SPELL);
}

TEST_F(DamageBuffsTest, AnAutoAttackGetsEachBuffOnce) {
	expectBuffsOnce(ORIGIN_MELEE);
}

// Agony skips the defenses of the target, but it is still a hit.
TEST_F(DamageBuffsTest, AgonyGetsEachBuffOnce) {
	expectBuffsOnce(ORIGIN_SPELL, COMBAT_AGONYDAMAGE);
}

// Reflections and charms hit without an origin.
TEST_F(DamageBuffsTest, AHitWithoutAnOriginGetsEachBuffOnce) {
	expectBuffsOnce(ORIGIN_NONE, COMBAT_LIFEDRAIN, true);
}

TEST_F(DamageBuffsTest, AReflectedHitAndItsReflectionGetTheirBuffsOnce) {
	const auto attacker = createPlayer();
	const auto reflector = createMonster(50);
	// One hit cannot reflect more than 1% of the maximum health of the attacker.
	const auto moreHealth = Condition::create(CONDITION_ATTRIBUTES, { .source = CONDITIONID_COMBAT, .duration = 60000 });
	moreHealth->setParameter(CONDITION_PARAM_STAT_MAXHITPOINTS, 10000);
	ASSERT_TRUE(attacker->addCondition(moreHealth));
	setDamageBuffs(reflector, attacker, 50, 150);
	// The reflector receives the double.
	setDamageBuffs(attacker, reflector, 100, 200);
	const auto attackerHealth = attacker->getHealth();
	const auto reflectorHealth = reflector->getHealth();

	CombatDamage damage;
	damage.origin = ORIGIN_SPELL;
	damage.primary.type = COMBAT_LIFEDRAIN;
	damage.primary.value = -PRIMARY;
	hit(attacker, reflector, damage);

	EXPECT_EQ(PRIMARY * 2, reflectorHealth - reflector->getHealth());
	// Half of the hit comes back: 40, then 20 with the dealt buff, then 30 with the received buff.
	EXPECT_EQ(30, attackerHealth - attacker->getHealth());
}

TEST_F(DamageBuffsTest, AConditionGetsEachBuffOnce) {
	for (const bool hasEvent : { false, true }) {
		for (const bool hasOwner : { false, true }) {
			for (const auto &buffs : BUFF_CASES) {
				SCOPED_TRACE(fmt::format("event {}, owner {}, dealt {}, received {}", hasEvent, hasOwner, buffs.dealt, buffs.received));
				const auto owner = createPlayer();
				const auto target = createTarget(false, hasEvent);
				setDamageBuffs(owner, target, buffs.dealt, buffs.received);
				const auto condition = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
				if (hasOwner) {
					condition->setParameter(CONDITION_PARAM_OWNER, static_cast<int32_t>(owner->getID()));
				}
				condition->addDamage(1, 2000, -PRIMARY);
				const auto health = target->getHealth();

				ASSERT_TRUE(target->addCondition(condition));

				EXPECT_EQ(hasOwner ? buffs.primary : PRIMARY * buffs.received / 100, health - target->getHealth());
			}
		}
	}
}
