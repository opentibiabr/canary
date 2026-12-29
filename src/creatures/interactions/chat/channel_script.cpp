/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/interactions/chat/channel_script.hpp"

#include "creatures/players/player.hpp"
#include "lua/scripts/luascript.hpp"
#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <string_view>

	#include <fmt/format.h>
#endif

namespace {
	// Prepares a call with the player as the first argument. Returns null when too many scripts are already running.
	[[nodiscard]] lua_State* beginCall(LuaScriptInterface &lua, int32_t callback, const std::shared_ptr<Player> &player) {
		if (!Lua::reserveScriptEnv()) {
			return nullptr;
		}

		Lua::getScriptEnv()->setScriptId(callback, &lua);
		lua_State* L = lua.getLuaState();
		lua.pushFunction(callback);
		Lua::pushSharedUserdata<Player>(L, player);
		return L;
	}

	[[nodiscard]] std::string describe(const Player &player, const std::string &channelName) {
		return fmt::format("Player {}, on channel {}", player.getName(), channelName);
	}

	void reportNesting(std::string_view event, std::string_view subject, std::string_view ending = ".") {
		g_logger().error("[{}::execute - {}] Call stack overflow. Too many lua script calls being nested{}", event, subject, ending);
	}

	// True keeps the class, a number replaces it, and anything else blocks the text.
	[[nodiscard]] std::optional<SpeakClasses> readSpeakResult(lua_State* L, SpeakClasses type) {
		if (lua_isnumber(L, -1)) {
			return Lua::getNumber<SpeakClasses>(L, -1);
		}

		const bool accepted = Lua::isBoolean(L, -1) && Lua::getBoolean(L, -1);
		return accepted ? std::optional(type) : std::nullopt;
	}
}

bool ChannelScript::load(LuaScriptInterface &lua, const std::string &file, const std::string &scriptName) {
	if (lua.loadFile(file, scriptName) != 0) {
		return false;
	}

	m_lua = &lua;
	// The metrics give the name of the script only from the second callback on, and onSpeak has no metrics.
	m_onSpeak = lua.getEvent("onSpeak");
	m_canJoin = lua.getEvent("canJoin");
	m_onJoin = lua.getEvent("onJoin");
	m_onLeave = lua.getEvent("onLeave");
	return true;
}

bool ChannelScript::canJoin(const std::shared_ptr<Player> &player, const std::string &channelName) const {
	if (m_canJoin == absent) {
		return true;
	}

	if (!beginCall(*m_lua, m_canJoin, player)) {
		reportNesting("CanJoinChannelEvent", describe(*player, channelName));
		return false;
	}
	return m_lua->callFunction(1);
}

bool ChannelScript::onJoin(const std::shared_ptr<Player> &player, const std::string &channelName) const {
	if (m_onJoin == absent) {
		return true;
	}

	if (!beginCall(*m_lua, m_onJoin, player)) {
		// This line never had the full stop, and who searches the log for it still finds it.
		reportNesting("OnJoinChannelEvent", describe(*player, channelName), "");
		return false;
	}
	return m_lua->callFunction(1);
}

void ChannelScript::onLeave(const std::shared_ptr<Player> &player, const std::string &channelName) const {
	if (m_onLeave == absent) {
		return;
	}

	if (!beginCall(*m_lua, m_onLeave, player)) {
		reportNesting("OnLeaveChannelEvent", describe(*player, channelName));
		return;
	}
	m_lua->callVoidFunction(1);
}

std::optional<SpeakClasses> ChannelScript::onSpeak(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &text) const {
	if (m_onSpeak == absent) {
		return type;
	}

	lua_State* L = beginCall(*m_lua, m_onSpeak, player);
	if (!L) {
		reportNesting("OnSpeakChannelEvent", fmt::format("Player {}, type {}", player->getName(), fmt::underlying(type)));
		return std::nullopt;
	}

	Lua::pushNumber(L, type);
	Lua::pushString(L, text);

	// The result can be a number, and the common call of the interface only gives a boolean.
	constexpr int arguments = 3;
	const int sizeBeforeCall = lua_gettop(L) - arguments - 1;
	std::optional<SpeakClasses> result;
	if (Lua::protectedCall(L, arguments, 1) != 0) {
		Lua::reportError(nullptr, Lua::popString(L));
	} else {
		result = readSpeakResult(L, type);
		lua_pop(L, 1);
	}

	if (lua_gettop(L) != sizeBeforeCall) {
		Lua::reportError(nullptr, "Stack size changed!");
	}

	Lua::resetScriptEnv();
	return result;
}
