/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition_protection.hpp"

#include "creatures/conditions/condition_rules.hpp"

void ConditionProtection::received(ConditionType_t type, int64_t now) {
	if (conditions::ruleOf(type).hasDelay) {
		m_entries[type].receivedAt = now;
	}
}
