/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/condition_support.hpp"
#include "creatures/conditions/effects/damage_effect.hpp"
#include "creatures/conditions/effects/fear_effect.hpp"
#include "creatures/conditions/effects/light_effect.hpp"
#include "creatures/conditions/effects/look_effect.hpp"
#include "creatures/conditions/effects/mana_shield_effect.hpp"
#include "creatures/conditions/effects/modifier_effect.hpp"
#include "creatures/conditions/effects/recovery_effects.hpp"
#include "creatures/conditions/effects/speed_effect.hpp"
#include "creatures/conditions/effects/state_effects.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <type_traits>
	#include <utility>
	#include <variant>
#endif

namespace conditions {
	// Every effect that exists. Big ones are boxed to keep the condition small.
	using Effect = std::variant<
		PlainState,
		SereneEffect,
		InvisibleEffect,
		CooldownEffect,
		SpeedEffect,
		LightEffect,
		RegenerationEffect,
		SoulEffect,
		ManaShieldEffect,
		FearEffect,
		ModifierEffect,
		Boxed<DamageEffect>,
		Boxed<LookEffect>>;

	template <typename T>
	[[nodiscard]] T &unbox(T &effect) {
		return effect;
	}
	template <typename T>
	[[nodiscard]] T &unbox(Boxed<T> &effect) {
		return *effect;
	}
	template <typename T>
	[[nodiscard]] const T &unbox(const Boxed<T> &effect) {
		return *effect;
	}

	// The position of an effect in the variant. The table of rules keeps this number.
	template <typename T>
	[[nodiscard]] consteval uint8_t effectIndex() {
		// Counted from 1, so 0 means that it was not found.
		constexpr uint8_t position = []<size_t... Index>(std::index_sequence<Index...>) {
			uint8_t found = 0;
			((std::is_same_v<std::variant_alternative_t<Index, Effect>, T> || std::is_same_v<std::variant_alternative_t<Index, Effect>, Boxed<T>> ? void(found = static_cast<uint8_t>(Index + 1)) : void()), ...);
			return found;
		}(std::make_index_sequence<std::variant_size_v<Effect>> {});
		static_assert(position != 0, "this effect is not in the variant");
		return static_cast<uint8_t>(position - 1);
	}

	// Creates the effect at a position of the variant, with its default values.
	[[nodiscard]] inline Effect makeEffect(uint8_t index) {
		static constexpr auto makers = []<size_t... Index>(std::index_sequence<Index...>) {
			return std::array { +[] { return Effect(std::in_place_index<Index>); }... };
		}(std::make_index_sequence<std::variant_size_v<Effect>> {});
		return makers.at(index)();
	}

	// The effect as the type T, or null when the condition uses another one.
	template <typename T>
	[[nodiscard]] T* effectAs(Effect &effect) {
		if (effect.index() != effectIndex<T>()) {
			return nullptr;
		}
		return &unbox(*std::get_if<effectIndex<T>()>(&effect));
	}
	template <typename T>
	[[nodiscard]] const T* effectAs(const Effect &effect) {
		if (effect.index() != effectIndex<T>()) {
			return nullptr;
		}
		return &unbox(*std::get_if<effectIndex<T>()>(&effect));
	}
} // namespace conditions
