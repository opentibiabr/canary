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
	#include <filesystem>
	#include <fstream>
	#include <memory>
	#include <optional>
	#include <random>
	#include <string>
	#include <string_view>
	#include <system_error>
	#include <utility>
	#include <vector>

	#include <fmt/format.h>
#endif

#include "config/configmanager.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "game/game.hpp"
#include "game/raids/raid.hpp"
#include "game/raids/raid_reader.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "injection_fixture.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lib/thread/thread_pool.hpp"
#include "lua/scripts/luascript.hpp"
#include "map/spectators.hpp"

// Runs the raids of the game with their own files, scripts and Lua state. The dispatcher does not run, so a test executes
// what is scheduled when it wants.
class RaidsTest : public ::testing::Test {
protected:
	explicit RaidsTest(bool isDisabled = false) :
		m_isDisabled(isDisabled) { }

	void SetUp() override {
		m_previousContainer = DI::getTestContainer();
		m_injection = std::make_unique<InjectionFixture>();

		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The ground of a tile needs an item type.
			items.emplace_back();
		}

		// Each test creates its own folder, so it never touches the files of another run.
		std::random_device random;
		std::filesystem::path candidate;
		do {
			candidate = std::filesystem::current_path() / fmt::format("canary_raids_test_{:08x}", random());
		} while (!std::filesystem::create_directory(candidate));
		m_directory = candidate;
		std::filesystem::create_directories(m_directory / "raids" / "scripts");
		const auto config = m_directory / "config.lua";
		std::ofstream(config) << "dataPackDirectory = \"" << m_directory.generic_string() << "\"\n"
							  << "luaScriptBytecodeCache = false\n"
							  << "disableLegacyRaids = " << (m_isDisabled ? "true" : "false") << '\n';
		(void)g_configManager().setConfigFileLua(config.string());
		ASSERT_TRUE(g_configManager().load());

		m_lua = g_luaEnvironment().getLuaState();
		ASSERT_NE(m_lua, nullptr);
		luaL_openlibs(m_lua);
		lua_register(m_lua, "startRaid", luaStartRaid);
		lua_register(m_lua, "reloadRaids", luaReloadRaids);
		m_luaStackSize = lua_gettop(m_lua);
	}

	void TearDown() override {
		if (m_lua) {
			EXPECT_EQ(lua_gettop(m_lua), m_luaStackSize) << "a script left something in the Lua stack";
		}
		// An announcement creates the webhook, which leaves a task that uses it.
		g_threadPool().wait_for_tasks();
		Spectators::clearCache();

		// The interface of the scripts can be destroyed after the Lua state that it uses.
		const bool previousShutdown = LuaEnvironment::shuttingDown;
		LuaEnvironment::shuttingDown = true;
		DI::setTestContainer(m_previousContainer);
		m_injection.reset();
		LuaEnvironment::shuttingDown = previousShutdown;
		Item::items.getItems().resize(m_originalItemCount);

		// Empty when the folder could not be created, and then there is nothing to remove.
		if (!m_directory.empty()) {
			std::error_code error;
			std::filesystem::remove_all(m_directory, error);
		}
	}

	[[nodiscard]] std::string getRaidsDirectory() const {
		return m_directory.generic_string() + "/raids/";
	}

	// The text of raids.xml, inside its root.
	void writeList(const std::string &entries) const {
		std::ofstream(getRaidsDirectory() + "raids.xml") << "<raids>" << entries << "</raids>";
	}

	// The file of one raid.
	void writeRaid(const std::string &fileName, const std::string &steps) const {
		std::ofstream(getRaidsDirectory() + fileName) << "<raid>" << steps << "</raid>";
	}

	void writeScript(const std::string &name, const std::string &code) const {
		std::ofstream(getRaidsDirectory() + "scripts/" + name) << code;
	}

	// Loads one raid called "Test", which the periodic check always chooses.
	void loadSteps(const std::string &steps, const std::string &attributes = {}) const {
		writeRaid("test.xml", steps);
		writeList(R"(<raid name="Test" file="test.xml" interval2="1" margin="0" )" + attributes + "/>");
		ASSERT_TRUE(g_game().raids.loadFromXml());
	}

	// Executes the call of the next step and returns how long it had to wait. Nothing when no step waits.
	static std::optional<uint32_t> runStep() {
		return runScheduled(stepContext);
	}

	// The same for the periodic check.
	static std::optional<uint32_t> runCheck() {
		return runScheduled("Raids::checkRaids");
	}

	[[nodiscard]] static size_t countScheduledSteps() {
		size_t count = 0;
		for (const auto &[eventId, task] : g_dispatcher().scheduledTasksRef) {
			if (task->getContext() == stepContext) {
				++count;
			}
		}
		return count;
	}

	// While no step is being executed, a raid that runs always has one that waits.
	[[nodiscard]] static bool isRunning() {
		return countScheduledSteps() != 0;
	}

	// From now on, the dispatcher refuses every call.
	static void stopDispatcher() {
		g_dispatcher().shutdown();
	}

	// Reads a global variable as text and clears it.
	[[nodiscard]] std::string takeLuaText(const std::string &name) const {
		lua_getglobal(m_lua, name.c_str());
		const auto text = Lua::popString(m_lua);
		lua_pushnil(m_lua);
		lua_setglobal(m_lua, name.c_str());
		return text;
	}

	[[nodiscard]] static bool hasLog(const std::string &level, const std::string &text) {
		return getLogger().hasLogEntry(level, text);
	}

	// The texts of all the announcements, from the first to the last.
	[[nodiscard]] static std::vector<std::string> getAnnouncements() {
		constexpr std::string_view prefix = "Broadcasted message: ";
		std::vector<std::string> texts;
		for (const auto &entry : getLogger().logs) {
			if (entry.message.starts_with(prefix)) {
				texts.push_back(entry.message.substr(prefix.size()));
			}
		}
		return texts;
	}

	[[nodiscard]] static std::shared_ptr<Monster> createMonsterInGame() {
		const auto monster = std::make_shared<Monster>(std::make_shared<MonsterType>("Test Monster"));
		monster->setID();
		g_game().addMonster(monster);
		return monster;
	}

private:
	static constexpr std::string_view stepContext = "Raid::executeRaidEvent";

	static std::optional<uint32_t> runScheduled(std::string_view context) {
		std::shared_ptr<Task> found;
		for (const auto &[eventId, task] : g_dispatcher().scheduledTasksRef) {
			if (task->getContext() == context) {
				EXPECT_EQ(found, nullptr) << "more than one call to " << context;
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

	[[nodiscard]] static const InMemoryLogger &getLogger() {
		return dynamic_cast<const InMemoryLogger &>(g_logger());
	}

	static int luaStartRaid(lua_State* L) {
		lua_pushnumber(L, g_game().raids.startRaid(Lua::getString(L, 1)));
		return 1;
	}

	static int luaReloadRaids(lua_State* L) {
		Lua::pushBoolean(L, g_game().raids.reload());
		return 1;
	}

	bool m_isDisabled = false;
	di::extension::injector<>* m_previousContainer = nullptr;
	std::unique_ptr<InjectionFixture> m_injection;
	std::filesystem::path m_directory;
	size_t m_originalItemCount = 0;
	lua_State* m_lua = nullptr;
	int m_luaStackSize = 0;
};
