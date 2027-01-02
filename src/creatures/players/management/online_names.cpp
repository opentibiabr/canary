/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/management/online_names.hpp"

void OnlineNames::add(const std::string &name) {
	m_names.insert(name);
}

void OnlineNames::remove(const std::string &name) {
	m_names.erase(name);
}

ReturnValue OnlineNames::findByStart(std::string_view start, std::string &result) const {
	// The names with the same start are together, so the first one and the next one are enough to know the answer.
	const auto first = m_names.lower_bound(start);
	if (first == m_names.end() || !first->starts_with(start)) {
		return RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE;
	}

	const auto second = std::next(first);
	if (second != m_names.end() && second->starts_with(start)) {
		return RETURNVALUE_NAMEISTOOAMBIGUOUS;
	}

	result = *first;
	return RETURNVALUE_NOERROR;
}
