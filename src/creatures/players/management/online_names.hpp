/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "declarations.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <functional>
	#include <memory>
	#include <set>
	#include <string>
	#include <string_view>
	#include <parallel_hashmap/phmap.h>
#endif

class Player;

/**
 * The online players by name, to find one by the full name or by the start of the name.
 * The texts of a search must be in lower case.
 */
class OnlineNames {
public:
	void add(const std::shared_ptr<Player> &player);
	void remove(const std::shared_ptr<Player> &player);

	[[nodiscard]] std::shared_ptr<Player> find(const std::string &name) const;

	/**
	 * Finds the only player whose name starts with the given text.
	 * @return RETURNVALUE_NAMEISTOOAMBIGUOUS when more than one name starts with the text, even if one of them is equal to it, and
	 * RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE when there is none. The player does not change in both cases.
	 */
	[[nodiscard]] ReturnValue findByStart(std::string_view start, std::shared_ptr<Player> &player) const;

private:
	phmap::flat_hash_map<std::string, std::weak_ptr<Player>> m_players;
	std::set<std::string, std::less<>> m_sortedNames;
};
