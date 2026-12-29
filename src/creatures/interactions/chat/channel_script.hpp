/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
	#include <optional>
	#include <string>
#endif

class LuaScriptInterface;
class Player;

enum SpeakClasses : uint8_t;

// The callbacks that a Lua file gives to a channel. All of them are optional, and without a callback the answer is yes.
// Any call can come back to the chat, so nothing here is read again after the script runs.
class ChannelScript {
public:
	// Runs the file and takes its callbacks. When the file fails, the callbacks from before stay.
	[[nodiscard]] bool load(LuaScriptInterface &lua, const std::string &file, const std::string &scriptName);

	[[nodiscard]] bool canJoin(const std::shared_ptr<Player> &player, const std::string &channelName) const;
	[[nodiscard]] bool onJoin(const std::shared_ptr<Player> &player, const std::string &channelName) const;
	void onLeave(const std::shared_ptr<Player> &player, const std::string &channelName) const;
	// The class that the text must have, or nothing when the script does not let it pass.
	[[nodiscard]] std::optional<SpeakClasses> onSpeak(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &text) const;

private:
	static constexpr int32_t absent = -1;

	// Owned by the chat, which lives longer than its channels. It is set when there is a callback.
	LuaScriptInterface* m_lua = nullptr;
	int32_t m_canJoin = absent;
	int32_t m_onJoin = absent;
	int32_t m_onLeave = absent;
	int32_t m_onSpeak = absent;
};
