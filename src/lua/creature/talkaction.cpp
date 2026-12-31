/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/talkaction.hpp"

#include "creatures/players/player.hpp"
#include "enums/account_group_type.hpp"
#include "enums/account_type.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/logger.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

namespace {
	// The numbers of an account type and of its group type are the same.
	static_assert(static_cast<int>(ACCOUNT_TYPE_NORMAL) == GROUP_TYPE_NORMAL);
	static_assert(static_cast<int>(ACCOUNT_TYPE_TUTOR) == GROUP_TYPE_TUTOR);
	static_assert(static_cast<int>(ACCOUNT_TYPE_SENIORTUTOR) == GROUP_TYPE_SENIORTUTOR);
	static_assert(static_cast<int>(ACCOUNT_TYPE_GAMEMASTER) == GROUP_TYPE_GAMEMASTER);
	static_assert(static_cast<int>(ACCOUNT_TYPE_COMMUNITYMANAGER) == GROUP_TYPE_COMMUNITYMANAGER);

	bool canUseGroup(uint8_t accountType, uint8_t groupType) {
		if (accountType == ACCOUNT_TYPE_GOD) {
			return true;
		}
		if (accountType < ACCOUNT_TYPE_NORMAL || accountType > ACCOUNT_TYPE_GOD) {
			g_logger().warn("[TalkActions::checkWord] Error invalid account type: {}", accountType);
			return groupType == GROUP_TYPE_NONE;
		}
		return groupType <= accountType;
	}

	std::string_view getFirstWord(std::string_view message) {
		return message.substr(0, message.find_first_of(" \t\n\v\f\r"));
	}

	std::string_view withoutLeadingSpaces(std::string_view text) {
		text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
		return text;
	}
}

void TalkAction::setWords(const std::vector<std::string> &words) {
	for (const auto &word : words) {
		if (!m_words.empty()) {
			m_words += ", ";
		}
		m_words += word;
	}
}

bool TalkAction::accepts(const Player &player, std::string_view textAfterWord) const {
	if (!canUseGroup(player.getAccountType(), m_groupType)) {
		return false;
	}
	if (hasParameter()) {
		return true;
	}
	const auto text = withoutLeadingSpaces(textAfterWord);
	return text.empty() || text == m_separator;
}

bool TalkAction::executeSay(const std::shared_ptr<Player> &player, const std::string &message, std::string_view textAfterWord, SpeakClasses type) const {
	auto parameter = withoutLeadingSpaces(textAfterWord);
	if (!hasParameter() && !parameter.empty()) {
		// Only the separator is there. Its first character is not for the script.
		parameter.remove_prefix(1);
	}

	// onSay(player, words, param, type)
	const auto describeCaller = [this, &player] {
		return fmt::format("[TalkAction::executeSay - Player {} words {}] ", player->getName(), m_words);
	};
	return m_function.callForAnswer(describeCaller, player, message, std::string(parameter), type);
}

TalkActions &TalkActions::getInstance() {
	return inject<TalkActions>();
}

void TalkActions::clear() {
	m_talkActions.clear();
	m_candidatesByWord.clear();
}

bool TalkActions::registerLuaEvent(const TalkAction_ptr &talkAction) {
	const auto &name = talkAction->getWords();
	if (!m_talkActions.try_emplace(name, talkAction).second) {
		return false;
	}

	// The name is cut at its commas, so a comma inside a word also separates two words. Without a comma it is one word as it is.
	const auto words = name.find(',') != std::string::npos ? split(name) : std::vector { name };
	for (const auto &word : words) {
		auto &candidates = m_candidatesByWord[word];
		auto changed = candidates ? *candidates : Candidates {};
		const auto place = std::ranges::upper_bound(changed, name, {}, &TalkAction::getWords);
		changed.insert(place, talkAction);
		candidates = std::make_shared<const Candidates>(std::move(changed));
	}
	return true;
}

TalkActionResult_t TalkActions::checkPlayerCanSayTalkAction(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &message) const {
	const auto word = getFirstWord(message);
	const auto found = m_candidatesByWord.find(word);
	if (found == m_candidatesByWord.end()) {
		return TALKACTION_CONTINUE;
	}

	// A script can register a talkaction or load all of them again. This copy keeps the list and the talkactions alive.
	const auto candidates = found->second;
	const auto textAfterWord = std::string_view(message).substr(word.size());
	for (const auto &talkAction : *candidates) {
		if (talkAction->accepts(*player, textAfterWord) && talkAction->executeSay(player, message, textAfterWord, type)) {
			return TALKACTION_BREAK;
		}
	}
	return TALKACTION_CONTINUE;
}
