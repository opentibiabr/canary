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
	#include <set>
	#include <string>
	#include <string_view>
#endif

/**
 * The names of the online players in alphabetical order, to find a player by the start of the name.
 * The names must be in lower case.
 */
class OnlineNames {
public:
	void add(const std::string &name);
	void remove(const std::string &name);

	/**
	 * Finds the only name that starts with the given text and copies it to the result.
	 * @return RETURNVALUE_NAMEISTOOAMBIGUOUS when more than one name starts with the text, even if one of them is equal to it, and
	 * RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE when there is none. The result does not change in both cases.
	 */
	[[nodiscard]] ReturnValue findByStart(std::string_view start, std::string &result) const;

private:
	std::set<std::string, std::less<>> m_names;
};
