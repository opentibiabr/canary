/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/condition_effects.hpp"
#include "creatures/creatures_definitions.hpp"
#include "enums/player_icons.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <cstdint>
	#include <string_view>
#endif

namespace conditions {
	// When the duration of a new condition is accepted by the existing one.
	enum class RefreshPolicy : uint8_t {
		// The common rule: the new one must not end earlier, and a permanent one stays permanent.
		NotEarlier,
		// Any duration, but a permanent one stays permanent.
		AnyDuration,
		// Always.
		Always,
	};

	// Everything about a type that is only data.
	struct ConditionRule {
		static constexpr uint8_t noEffect = 255;
		static constexpr PlayerIcon noIcon = PlayerIcon::Count;

		ConditionType_t type = CONDITION_NONE;
		// Which effect it uses. A type without one cannot be created.
		uint8_t effect = noEffect;
		PlayerIcon icon = noIcon;
		// When above 0, the sub id from 1 to this number chooses the icon, counting from "icon".
		uint8_t iconsBySubId = 0;
		RefreshPolicy refresh = RefreshPolicy::NotEarlier;
		// It stays after a normal death.
		bool keptOnDeath = false;
		// An accepted refresh plays the add sound.
		bool playsAddSound = false;
		// A cleanse can remove it.
		bool canBeCleansed = false;
		// It can receive the persistent mark.
		bool canPersist = false;
		// How a player with it feels. It completes the messages "You are" and "You are no longer".
		std::string_view feeling = {};
		// The player reads the message when combat adds it.
		bool toldWhenInflicted = false;
		// After combat gives it, the player does not receive it again for a while.
		bool hasDelay = false;
		// A player who has it can also be hurt in a protection zone.
		bool hurtsInProtectionZone = false;
		// The time also passes while the player is offline.
		bool passesOffline = false;
		// It takes this other type out of the creature when it enters.
		ConditionType_t opposite = CONDITION_NONE;

		[[nodiscard]] constexpr bool exists() const {
			return effect != noEffect;
		}
	};

	// One row for each type, in the order of the numbers.
	inline constexpr std::array<ConditionRule, CONDITION_COUNT> conditionRules { {
		{ .type = CONDITION_NONE },
		{ .type = CONDITION_POISON, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Poison, .refresh = RefreshPolicy::Always, .canBeCleansed = true, .feeling = "poisoned", .toldWhenInflicted = true, .hasDelay = true, .hurtsInProtectionZone = true },
		{ .type = CONDITION_FIRE, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Burn, .refresh = RefreshPolicy::Always, .canBeCleansed = true, .feeling = "burning", .hasDelay = true, .hurtsInProtectionZone = true },
		{ .type = CONDITION_ENERGY, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Energy, .refresh = RefreshPolicy::Always, .canBeCleansed = true, .feeling = "electrified", .hasDelay = true, .hurtsInProtectionZone = true },
		{ .type = CONDITION_BLEEDING, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Bleeding, .refresh = RefreshPolicy::Always, .canBeCleansed = true, .feeling = "bleeding", .toldWhenInflicted = true, .hasDelay = true, .hurtsInProtectionZone = true },
		{ .type = CONDITION_HASTE, .effect = effectIndex<SpeedEffect>(), .icon = PlayerIcon::Haste, .refresh = RefreshPolicy::AnyDuration, .opposite = CONDITION_PARALYZE },
		{ .type = CONDITION_PARALYZE, .effect = effectIndex<SpeedEffect>(), .icon = PlayerIcon::Paralyze, .refresh = RefreshPolicy::AnyDuration, .canBeCleansed = true, .feeling = "paralyzed", .toldWhenInflicted = true, .hasDelay = true, .opposite = CONDITION_HASTE },
		{ .type = CONDITION_OUTFIT, .effect = effectIndex<LookEffect>() },
		{ .type = CONDITION_INVISIBLE, .effect = effectIndex<InvisibleEffect>(), .playsAddSound = true },
		{ .type = CONDITION_LIGHT, .effect = effectIndex<LightEffect>() },
		{ .type = CONDITION_MANASHIELD, .effect = effectIndex<ManaShieldEffect>(), .icon = PlayerIcon::ManaShield, .refresh = RefreshPolicy::Always },
		{ .type = CONDITION_INFIGHT, .effect = effectIndex<PlainState>(), .icon = PlayerIcon::Swords, .playsAddSound = true },
		{ .type = CONDITION_DRUNK, .effect = effectIndex<PlainState>(), .icon = PlayerIcon::Drunk, .playsAddSound = true, .feeling = "drunk", .toldWhenInflicted = true },
		{ .type = CONDITION_EXHAUST, .effect = effectIndex<PlainState>(), .playsAddSound = true },
		{ .type = CONDITION_REGENERATION, .effect = effectIndex<RegenerationEffect>() },
		{ .type = CONDITION_SOUL, .effect = effectIndex<SoulEffect>() },
		{ .type = CONDITION_DROWN, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Drowning, .refresh = RefreshPolicy::Always, .feeling = "drowning", .toldWhenInflicted = true, .hasDelay = true },
		{ .type = CONDITION_MUTED, .effect = effectIndex<PlainState>(), .keptOnDeath = true, .playsAddSound = true, .passesOffline = true },
		{ .type = CONDITION_CHANNELMUTEDTICKS, .effect = effectIndex<PlainState>(), .playsAddSound = true, .passesOffline = true },
		{ .type = CONDITION_YELLTICKS, .effect = effectIndex<PlainState>(), .playsAddSound = true, .passesOffline = true },
		{ .type = CONDITION_ATTRIBUTES, .effect = effectIndex<ModifierEffect>() },
		{ .type = CONDITION_FREEZING, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Freezing, .refresh = RefreshPolicy::Always, .canBeCleansed = true, .feeling = "freezing", .toldWhenInflicted = true, .hasDelay = true },
		{ .type = CONDITION_DAZZLED, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Dazzled, .refresh = RefreshPolicy::Always, .canBeCleansed = true, .feeling = "dazzled", .toldWhenInflicted = true, .hurtsInProtectionZone = true },
		{ .type = CONDITION_CURSED, .effect = effectIndex<DamageEffect>(), .icon = PlayerIcon::Cursed, .refresh = RefreshPolicy::Always, .canBeCleansed = true, .feeling = "cursed", .toldWhenInflicted = true, .hasDelay = true, .hurtsInProtectionZone = true },
		{ .type = CONDITION_EXHAUST_COMBAT, .effect = effectIndex<PlainState>(), .playsAddSound = true },
		{ .type = CONDITION_EXHAUST_HEAL, .effect = effectIndex<PlainState>(), .playsAddSound = true },
		{ .type = CONDITION_PACIFIED, .effect = effectIndex<PlainState>(), .playsAddSound = true },
		{ .type = CONDITION_SPELLCOOLDOWN, .effect = effectIndex<CooldownEffect>(), .keptOnDeath = true },
		{ .type = CONDITION_SPELLGROUPCOOLDOWN, .effect = effectIndex<CooldownEffect>(), .keptOnDeath = true },
		{ .type = CONDITION_ROOTED, .effect = effectIndex<PlainState>(), .icon = PlayerIcon::Rooted, .playsAddSound = true, .canBeCleansed = true, .feeling = "rooted", .toldWhenInflicted = true },
		{ .type = CONDITION_FEARED, .effect = effectIndex<FearEffect>(), .icon = PlayerIcon::Feared, .canBeCleansed = true, .feeling = "feared", .toldWhenInflicted = true },
		{ .type = CONDITION_LESSERHEX, .effect = effectIndex<ModifierEffect>(), .icon = PlayerIcon::LesserHex, .canBeCleansed = true, .feeling = "hexed", .toldWhenInflicted = true },
		{ .type = CONDITION_INTENSEHEX, .effect = effectIndex<ModifierEffect>(), .icon = PlayerIcon::IntenseHex, .canBeCleansed = true, .feeling = "hexed", .toldWhenInflicted = true },
		{ .type = CONDITION_GREATERHEX, .effect = effectIndex<ModifierEffect>(), .icon = PlayerIcon::GreaterHex, .canBeCleansed = true, .feeling = "hexed", .toldWhenInflicted = true },
		{ .type = CONDITION_BAKRAGORE, .effect = effectIndex<PlainState>(), .playsAddSound = true, .canPersist = true },
		{ .type = CONDITION_GOSHNARTAINT, .effect = effectIndex<PlainState>(), .icon = PlayerIcon::GoshnarTaint1, .iconsBySubId = 5, .keptOnDeath = true, .playsAddSound = true },
		{ .type = CONDITION_POWERLESS, .effect = effectIndex<PlainState>(), .icon = PlayerIcon::Powerless, .playsAddSound = true },
		// Reserved, it cannot be created.
		{ .type = CONDITION_AGONY },
		{ .type = CONDITION_SERENE, .effect = effectIndex<SereneEffect>(), .playsAddSound = true },
		{ .type = CONDITION_MENTOROTHER, .effect = effectIndex<ModifierEffect>(), .icon = PlayerIcon::MentorOther },
	} };

	// Each row is in the position of its type, so no type was forgotten or repeated, and every message has its word.
	static_assert([] {
		for (size_t number = 0; number < conditionRules.size(); ++number) {
			const ConditionRule &rule = conditionRules[number];
			const bool isReserved = rule.type == CONDITION_NONE || rule.type == CONDITION_AGONY;
			if (rule.type != number || rule.exists() == isReserved) {
				return false;
			}
			if ((rule.canBeCleansed || rule.toldWhenInflicted) && rule.feeling.empty()) {
				return false;
			}
		}
		return true;
	}(),
	              "the table of rules must have one row for each condition type, in order, and a word for each message");

	// The rule of a type. Any number is accepted: unknown ones get the row of "none", which cannot be created.
	[[nodiscard]] constexpr const ConditionRule &ruleOf(ConditionType_t type) {
		return conditionRules[type < conditionRules.size() ? type : CONDITION_NONE];
	}

	// The levels of the hex. A cleanse treats them as one condition.
	inline constexpr std::array hexLevels { CONDITION_LESSERHEX, CONDITION_INTENSEHEX, CONDITION_GREATERHEX };

	[[nodiscard]] constexpr bool isHex(ConditionType_t type) {
		return std::ranges::find(hexLevels, type) != hexLevels.end();
	}
} // namespace conditions
