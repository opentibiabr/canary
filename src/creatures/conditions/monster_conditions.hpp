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
	#include <memory>
	#include <optional>
	#include <string_view>
#endif

class Condition;
class MonsterSpell;

// The conditions that the spells of the monsters give. They are created once, when the monster is loaded.
namespace conditions {
	struct MonsterState {
		// Null when the spell does not say what is needed.
		std::shared_ptr<Condition> condition;
		// It is an attack, not a help.
		bool aggressive = true;
	};

	// The state that a spell with this name, in lower case, gives. It is empty when the name is of another kind of spell.
	[[nodiscard]] std::optional<MonsterState> createMonsterState(std::string_view spellName, const MonsterSpell &spell);
	// The damage over time that comes with any spell. Returns null when its type is not a type of damage.
	[[nodiscard]] std::shared_ptr<Condition> createMonsterDamage(const MonsterSpell &spell);
} // namespace conditions
