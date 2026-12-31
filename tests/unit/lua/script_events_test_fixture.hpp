/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdint>
	#include <functional>
	#include <memory>
	#include <optional>
	#include <string>
	#include <string_view>
	#include <utility>
	#include <vector>
#endif

#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/player.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "injection_fixture.hpp"
#include "lua/functions/events/creature_event_functions.hpp"
#include "lua/functions/events/global_event_functions.hpp"
#include "lua/scripts/scripts.hpp"

// Runs scripts with the real functions of the creature and global events, in the interface that the events use. The dispatcher does
// not run, so a test executes what is scheduled when it wants.
class ScriptEventsTest : public ::testing::Test {
protected:
	void SetUp() override {
		m_previousContainer = DI::getTestContainer();
		m_injection = std::make_unique<InjectionFixture>();
		m_lua = g_luaEnvironment().getLuaState();
		ASSERT_NE(nullptr, m_lua);
		luaL_openlibs(m_lua);
		for (const auto* className : creatureClasses) {
			luaL_newmetatable(m_lua, className);
			lua_pushcfunction(m_lua, Lua::luaGarbageCollection);
			lua_setfield(m_lua, -2, "__gc");
		}
		CreatureEventFunctions::init(m_lua);
		GlobalEventFunctions::init(m_lua);
		lua_register(m_lua, "write", luaWrite);
		lua_register(m_lua, "act", luaAct);
		ASSERT_TRUE(g_scripts().getScriptInterface().initState());
		lua_settop(m_lua, 0);
	}

	void TearDown() override {
		EXPECT_EQ(0, lua_gettop(m_lua)) << "something was left in the Lua stack";
		s_action = nullptr;
		s_texts.clear();
		releaseLanes();

		// The interface of the scripts lives as long as the process, so it needs a Lua state that is still open.
		static auto &lastInjection = *new InjectionFixture;
		DI::setTestContainer(&lastInjection.injector);
		(void)g_scripts().getScriptInterface().initState();
		DI::setTestContainer(m_previousContainer);
		m_injection.reset();
	}

	/// Runs a script and returns its result as text.
	std::string run(const std::string &source) const {
		std::string result;
		if (luaL_dostring(m_lua, source.c_str()) != 0) {
			ADD_FAILURE() << lua_tostring(m_lua, -1);
		} else if (lua_gettop(m_lua) > 0) {
			result = lua_tostring(m_lua, -1);
		}
		lua_settop(m_lua, 0);
		return result;
	}

	/// Leaves the function of a script on the top of the stack, where the events take it from.
	void pushFunction(const std::string &body) const {
		ASSERT_EQ(0, luaL_loadstring(m_lua, body.c_str())) << lua_tostring(m_lua, -1);
	}

	/// The texts that the scripts wrote since the last question.
	[[nodiscard]] static std::vector<std::string> takeTexts() {
		return std::exchange(s_texts, {});
	}

	/// What the function act() of the scripts does.
	static void setAction(std::function<void()> action) {
		s_action = std::move(action);
	}

	/// The fixture of the injection cannot be asked for it, because it clears the logs each time.
	[[nodiscard]] static const InMemoryLogger &getLogger() {
		return dynamic_cast<const InMemoryLogger &>(g_logger());
	}
	[[nodiscard]] static size_t countLogs(std::string_view level, std::string_view text) {
		return std::ranges::count_if(getLogger().logs, [level, text](const auto &entry) {
			return entry.level == level && entry.message.find(text) != std::string::npos;
		});
	}

	[[nodiscard]] static std::shared_ptr<Monster> createMonster(const std::string &name) {
		return std::make_shared<Monster>(std::make_shared<MonsterType>(name));
	}
	[[nodiscard]] static std::shared_ptr<Player> createPlayer(const std::string &name) {
		const auto player = std::make_shared<Player>();
		player->setName(name);
		return player;
	}

	[[nodiscard]] static size_t countWakeUps(std::string_view context) {
		size_t count = 0;
		for (const auto &[eventId, task] : g_dispatcher().scheduledTasksRef) {
			count += task->getContext() == context ? 1 : 0;
		}
		return count;
	}

	/// Executes the only wake-up that is pending and returns how long it had to wait. Nothing when there is none.
	static std::optional<uint32_t> runWakeUp(std::string_view context) {
		std::shared_ptr<Task> found;
		for (const auto &[eventId, task] : g_dispatcher().scheduledTasksRef) {
			if (task->getContext() == context) {
				EXPECT_EQ(nullptr, found) << "more than one wake-up of " << context;
				found = task;
			}
		}
		if (!found) {
			return std::nullopt;
		}

		// The dispatcher also forgets the call before it executes it.
		g_dispatcher().scheduledTasksRef.erase(found->getId());
		g_dispatcher().releaseDispatcherSlot(*found);
		EXPECT_TRUE(found->execute());
		return found->getDelay();
	}

	/// The dispatcher refuses the calls of these lanes, because it already has as many as it can, until they are released.
	static void fillLanes() {
		for (const auto lane : { DispatcherLane::Maintenance, DispatcherLane::WorldCommit }) {
			while (g_dispatcher().tryReserveLaneSlot(lane)) {
				s_filledLanes.push_back(lane);
			}
		}
	}
	static void releaseLanes() {
		for (const auto lane : std::exchange(s_filledLanes, {})) {
			g_dispatcher().releaseLaneSlot(lane);
		}
	}

	/// From now on, the dispatcher refuses every call, as when the server closes.
	static void stopDispatcher() {
		g_dispatcher().shutdown();
	}

private:
	static constexpr std::array creatureClasses { "Player", "Monster", "Npc" };

	/// Writes its arguments with a space between them. A creature is written with its class and name, and a table with its fields.
	static int luaWrite(lua_State* L) {
		std::string text;
		for (int i = 1; i <= lua_gettop(L); ++i) {
			text += (i > 1 ? " " : "") + describe(L, i);
		}
		s_texts.push_back(text);
		return 0;
	}

	static int luaAct(lua_State*) {
		if (s_action) {
			s_action();
		}
		return 0;
	}

	static std::string describe(lua_State* L, int index) {
		if (lua_isnil(L, index)) {
			return "nil";
		}
		if (lua_isboolean(L, index)) {
			return Lua::getBoolean(L, index) ? "true" : "false";
		}
		if (lua_istable(L, index)) {
			std::string fields;
			for (const auto* field : { "uid", "itemid", "actionid", "type" }) {
				lua_getfield(L, index, field);
				fields += Lua::popString(L);
			}
			return "{" + fields + "}";
		}
		for (const auto* className : creatureClasses) {
			if (luaL_testudata(L, index, className)) {
				const auto creature = *static_cast<std::shared_ptr<Creature>*>(lua_touserdata(L, index));
				return fmt::format("{}:{}", className, creature->getName());
			}
		}
		return Lua::getString(L, index);
	}

	inline static std::vector<std::string> s_texts;
	inline static std::vector<DispatcherLane> s_filledLanes;
	inline static std::function<void()> s_action;

	di::extension::injector<>* m_previousContainer = nullptr;
	std::unique_ptr<InjectionFixture> m_injection;
	lua_State* m_lua = nullptr;
};
