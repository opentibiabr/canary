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
	#include <random>
	#include <string>
	#include <vector>

	#include <fmt/format.h>
#endif

#include "config/configmanager.hpp"
#include "creatures/interactions/chat/chat.hpp"
#include "creatures/interactions/chat/chat_channel.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/grouping/guild.hpp"
#include "creatures/players/grouping/party.hpp"
#include "creatures/players/player.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "injection_fixture.hpp"
#include "items/item.hpp"
#include "lua/functions/lua_functions_loader.hpp"
#include "server/network/message/outputmessage.hpp"
#include "server/network/protocol/protocolgame.hpp"

// Runs the chat with its own files, scripts and Lua state. Each player has a client, so a test can read the packets.
class ChatTest : public ::testing::Test {
protected:
	using Packets = std::vector<std::string>;

	void SetUp() override {
		m_previousContainer = DI::getTestContainer();
		m_injection = std::make_unique<InjectionFixture>();

		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The player creates an inbox, which needs an item type.
			items.emplace_back();
		}

		// Each test creates its own folder, so it never touches the files of another run.
		std::random_device random;
		std::filesystem::path candidate;
		do {
			candidate = std::filesystem::current_path() / fmt::format("canary_chat_test_{:08x}", random());
		} while (!std::filesystem::create_directory(candidate));
		m_directory = candidate;
		std::filesystem::create_directories(m_directory / "chatchannels" / "scripts");
		const auto config = m_directory / "config.lua";
		std::ofstream(config) << "coreDirectory = \"" << m_directory.generic_string() << "\"\nluaScriptBytecodeCache = false\n";
		(void)g_configManager().setConfigFileLua(config.string());
		ASSERT_TRUE(g_configManager().load());

		m_lua = g_luaEnvironment().getLuaState();
		ASSERT_NE(m_lua, nullptr);
		luaL_openlibs(m_lua);
		Lua::registerClass(m_lua, "Player", "");
		Lua::registerMetaMethod(m_lua, "Player", "__gc", Lua::luaSharedPtrGarbageCollection<Player>);
		lua_register(m_lua, "isMember", luaIsMember);
		lua_register(m_lua, "openChannel", luaOpenChannel);
		lua_register(m_lua, "closeChannel", luaCloseChannel);
		lua_register(m_lua, "reloadChannels", luaReloadChannels);
		m_luaStackSize = lua_gettop(m_lua);
	}

	void TearDown() override {
		for (const auto &player : m_players) {
			player->setGuild(nullptr);
			player->setParty(nullptr);
		}
		m_players.clear();
		// The scripts can still hold players that they received.
		if (m_lua) {
			EXPECT_EQ(lua_gettop(m_lua), m_luaStackSize) << "a callback left something in the Lua stack";
			lua_gc(m_lua, LUA_GCCOLLECT, 0);
		}
		Item::items.getItems().resize(m_originalItemCount);

		// The interface of the scripts can be destroyed after the Lua state that it uses.
		const bool previousShutdown = LuaEnvironment::shuttingDown;
		LuaEnvironment::shuttingDown = true;
		DI::setTestContainer(m_previousContainer);
		m_injection.reset();
		LuaEnvironment::shuttingDown = previousShutdown;

		// Empty when the folder could not be created, and then there is nothing to remove.
		if (!m_directory.empty()) {
			std::error_code error;
			std::filesystem::remove_all(m_directory, error);
		}
	}

	std::shared_ptr<Player> createPlayer(uint32_t guid, const std::string &name) {
		const auto player = std::make_shared<Player>(std::make_shared<ProtocolGame>(nullptr));
		player->setName(name);
		player->setGUID(guid);
		player->setID();
		player->setGroup(std::make_shared<Group>());
		m_players.push_back(player);
		return player;
	}

	std::shared_ptr<Player> createPremiumPlayer(uint32_t guid, const std::string &name) {
		const auto player = createPlayer(guid, name);
		player->setFlag(PlayerFlags_t::IsAlwaysPremium);
		return player;
	}

	// The fixture stops keeping the player, so a test of lifetime can release it.
	void forget(const std::shared_ptr<Player> &player) {
		std::erase(m_players, player);
	}

	static std::shared_ptr<Guild> createGuild(uint32_t id, const std::string &name) {
		const auto guild = std::make_shared<Guild>(id, name);
		guild->addRank(1, "Member", 1);
		guild->addRank(2, "Vice Leader", 2);
		return guild;
	}

	void writeChannels(const std::string &channels) const {
		std::ofstream(m_directory / "chatchannels" / "chatchannels.xml") << "<channels>" << channels << "</channels>";
	}

	void writeScript(const std::string &name, const std::string &code) const {
		std::ofstream(m_directory / "chatchannels" / "scripts" / name) << code;
	}

	void runLua(const std::string &code) const {
		ASSERT_EQ(luaL_dostring(m_lua, code.c_str()), 0) << lua_tostring(m_lua, -1);
	}

	// Reads a global variable as text and clears it.
	[[nodiscard]] std::string takeLuaText(const std::string &name) const {
		lua_getglobal(m_lua, name.c_str());
		const auto text = Lua::popString(m_lua);
		lua_pushnil(m_lua);
		lua_setglobal(m_lua, name.c_str());
		return text;
	}

	// The packets that the client of the player received since the last call, one line for each.
	[[nodiscard]] static Packets takePackets(const std::shared_ptr<Player> &player) {
		Packets packets;
		const auto message = std::exchange(player->getClient()->getCurrentBuffer(), nullptr);
		if (!message) {
			return packets;
		}

		message->setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
		while (message->getUnreadBytes() > 0) {
			packets.push_back(readPacket(*message));
		}
		return packets;
	}

	[[nodiscard]] static std::vector<uint16_t> getListedIds(const std::shared_ptr<Player> &player) {
		std::vector<uint16_t> ids;
		for (const auto &channel : g_chat().getChannelList(player)) {
			ids.push_back(channel->getId());
		}
		return ids;
	}

	// How many messages of the day wait to be sent.
	[[nodiscard]] static size_t countScheduledMotds() {
		size_t count = 0;
		for (const auto &[eventId, task] : g_dispatcher().scheduledTasksRef) {
			if (task->getContext() == "Game::sendGuildMotd") {
				EXPECT_EQ(task->getDelay(), 150U);
				++count;
			}
		}
		return count;
	}

	[[nodiscard]] static bool hasLog(const std::string &level, const std::string &text) {
		return dynamic_cast<const InMemoryLogger &>(g_logger()).hasLogEntry(level, text);
	}

private:
	[[nodiscard]] static std::string readPacket(NetworkMessage &message) {
		switch (const auto opcode = message.getByte()) {
			case 0xB3:
				return fmt::format("close {}", message.get<uint16_t>());
			case 0xB4: {
				const auto type = message.getByte();
				message.get<uint16_t>(); // The channel, which only these messages have.
				return fmt::format("text {} {}", type, message.getString());
			}
			case 0xF3: {
				static constexpr std::array events { "join", "leave", "invite", "exclude" };
				const auto channelId = message.get<uint16_t>();
				const auto name = message.getString();
				return fmt::format("{} {} {}", events.at(message.getByte()), channelId, name);
			}
			case 0xAA:
				return readTalk(message);
			default:
				ADD_FAILURE() << "Unexpected packet " << static_cast<int>(opcode);
				message.skipBytes(static_cast<int16_t>(message.getUnreadBytes()));
				return "unknown";
		}
	}

	[[nodiscard]] static std::string readTalk(NetworkMessage &message) {
		const bool fromPlayer = message.get<uint32_t>() != 0;
		const auto author = message.getString();
		if (fromPlayer) {
			message.getByte();
		}
		message.get<uint16_t>(); // Level.
		const auto type = message.getByte();
		const auto channelId = message.get<uint16_t>();
		const auto text = message.getString();
		return fmt::format("{} {} {} [{}] {}", fromPlayer ? "talk" : "broadcast", channelId, type, author, text);
	}

	static int luaIsMember(lua_State* L) {
		const auto channel = g_chat().getChannelById(Lua::getNumber<uint16_t>(L, 2));
		Lua::pushBoolean(L, channel && channel->hasUser(Lua::getUserdataShared<Player>(L, 1, "Player")));
		return 1;
	}

	static int luaOpenChannel(lua_State* L) {
		Lua::pushBoolean(L, g_chat().addUserToChannel(Lua::getUserdataShared<Player>(L, 1, "Player"), Lua::getNumber<uint16_t>(L, 2)) != nullptr);
		return 1;
	}

	static int luaCloseChannel(lua_State* L) {
		Lua::pushBoolean(L, g_chat().removeUserFromChannel(Lua::getUserdataShared<Player>(L, 1, "Player"), Lua::getNumber<uint16_t>(L, 2)));
		return 1;
	}

	static int luaReloadChannels(lua_State* L) {
		Lua::pushBoolean(L, g_chat().load());
		return 1;
	}

	di::extension::injector<>* m_previousContainer = nullptr;
	std::unique_ptr<InjectionFixture> m_injection;
	std::filesystem::path m_directory;
	std::vector<std::shared_ptr<Player>> m_players;
	size_t m_originalItemCount = 0;
	lua_State* m_lua = nullptr;
	int m_luaStackSize = 0;
};
