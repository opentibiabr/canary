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
	#include <functional>
	#include <map>
	#include <memory>
	#include <string>
	#include <string_view>
	#include <unordered_map>
	#include <utility>
	#include <vector>
#endif

#include "declarations.hpp"
#include "lua/scripts/script_function.hpp"
#include "utils/transparent_string_hash.hpp"

class Player;
class TalkAction;
using TalkAction_ptr = std::shared_ptr<TalkAction>;

/// A command that a player gives by writing one of its words in any chat.
class TalkAction final {
public:
	/// All the words in one text, such as "/pos, !pos". It is also the name of the talkaction.
	const std::string &getWords() const {
		return m_words;
	}
	void setWords(const std::vector<std::string> &words);

	const std::string &getDescription() const {
		return m_description;
	}
	void setDescription(std::string_view description) {
		m_description = description;
	}

	void setSeparator(std::string separator) {
		m_separator = std::move(separator);
	}

	uint8_t getGroupType() const {
		return m_groupType;
	}
	void setGroupType(uint8_t groupType) {
		m_groupType = groupType;
	}

	/// Takes the function on the top of the Lua stack. With any other value there the talkaction has no function.
	bool loadFunction() {
		return m_function.bindFromStack("TalkAction");
	}
	[[nodiscard]] bool hasFunction() const {
		return m_function.isBound();
	}

	/// If the account of the player may use it and it accepts what is written after the word.
	[[nodiscard]] bool accepts(const Player &player, std::string_view textAfterWord) const;

	/// Calls the function of the script. The script can load all the scripts again, so the caller keeps this object alive.
	[[nodiscard]] bool executeSay(const std::shared_ptr<Player> &player, const std::string &message, std::string_view textAfterWord, SpeakClasses type) const;

private:
	/// With a space as the separator the talkaction has a parameter. With any other text it has none.
	[[nodiscard]] bool hasParameter() const {
		return m_separator == " ";
	}

	ScriptFunction m_function;
	std::string m_words;
	std::string m_description;
	std::string m_separator = "\"";
	uint8_t m_groupType = 0;
};

class TalkActions {
public:
	TalkActions() = default;

	// non-copyable
	TalkActions(const TalkActions &) = delete;
	TalkActions &operator=(const TalkActions &) = delete;

	static TalkActions &getInstance();

	/// Runs the talkactions of the first word of the message, until one of them answers true.
	TalkActionResult_t checkPlayerCanSayTalkAction(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &message) const;

	/// Returns false when there is already one with the same name.
	bool registerLuaEvent(const TalkAction_ptr &talkAction);
	void clear();

	const std::map<std::string, TalkAction_ptr, std::less<>> &getTalkActionsMap() const {
		return m_talkActions;
	}

private:
	/// The talkactions of one word, by the order of their names. A list never changes: a registration makes a new one.
	using Candidates = std::vector<TalkAction_ptr>;

	std::map<std::string, TalkAction_ptr, std::less<>> m_talkActions;
	std::unordered_map<std::string, std::shared_ptr<const Candidates>, TransparentStringHasher, std::equal_to<>> m_candidatesByWord;
};

constexpr auto g_talkActions = TalkActions::getInstance;
