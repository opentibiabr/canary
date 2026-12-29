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
	// Every effect that exists. They live inside the condition, so a copy of it is one allocation.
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
		DamageEffect,
		LookEffect>;

	// The position of an effect in the variant. The table of rules keeps this number.
	template <typename T>
	[[nodiscard]] consteval uint8_t effectIndex() {
		// Counted from 1, so 0 means that it was not found.
		constexpr uint8_t position = []<size_t... Index>(std::index_sequence<Index...>) {
			uint8_t found = 0;
			((std::is_same_v<std::variant_alternative_t<Index, Effect>, T> ? void(found = static_cast<uint8_t>(Index + 1)) : void()), ...);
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

	// The steps of an effect. Each effect declares only the ones it needs, and Condition does what is said here for the
	// others. A step is found by its name, so one with wrong parameters does not compile.

	// void create(int32_t). Receives the number given when the condition is created. Without it, the number is not used.
	template <typename T>
	concept HasCreate = requires { &T::create; };
	// bool setParameter(const EffectContext &, int32_t parameter, int32_t value). Returns false when the parameter is not
	// used, as without it.
	template <typename T>
	concept HasSetParameter = requires { &T::setParameter; };
	// bool start(const EffectContext &). Returns false when the condition refuses to start. Then nothing was changed on the
	// creature. Without it, the condition starts.
	template <typename T>
	concept HasStart = requires { &T::start; };
	// Clock tick(const EffectContext &, uint32_t elapsed). Without it, the time runs.
	template <typename T>
	concept HasTick = requires { &T::tick; };
	// void end(const EffectContext &). Undoes the effect. The condition already left the set.
	template <typename T>
	concept HasEnd = requires { &T::end; };
	// void restore(const EffectContext &). Another equal condition was undone while this one runs. Only needed when the server
	// calls scripts before it applies the change, and the change replaces a value instead of adding to it.
	template <typename T>
	concept HasRestore = requires { &T::restore; };

	// A refresh has three steps. They receive the new condition and its effect, except the last one.
	//
	// static constexpr bool needsCreature. When it is true, a refresh without a creature is refused.
	template <typename T>
	concept NeedsCreature = requires { requires T::needsCreature; };
	// bool admit(const EffectContext &, const Condition &, const T &). Can refuse the new condition before the rule of the
	// duration is checked.
	template <typename T>
	concept HasAdmit = requires { &T::admit; };
	// void renew(const EffectContext &, const Condition &, const T &). Takes the values of an accepted condition. The duration
	// is already the new one.
	template <typename T>
	concept HasRenew = requires { &T::renew; };
	// void refreshed(const EffectContext &). Runs at the end, accepted or not.
	template <typename T>
	concept HasRefreshed = requires { &T::refreshed; };

	// template <typename Self, typename Owner, typename Archive> static void saved(Self &, Owner &, Archive &). Declares the
	// saved values. The owner is here because only some effects save it.
	template <typename T, typename Archive>
	concept HasSaved = requires { &T::template saved<T, uint32_t, Archive>; };
	// void loaded(const EffectContext &). Runs after all values were read.
	template <typename T>
	concept HasLoaded = requires { &T::loaded; };
	// PlayerIcon icon(PlayerIcon fromRule) const. Changes the icon of the table of rules when it depends on the values.
	template <typename T>
	concept HasIcon = requires { &T::icon; };

	// The effect as the type T, or null when the condition uses another one.
	template <typename T>
	[[nodiscard]] T* effectAs(Effect &effect) {
		if (effect.index() != effectIndex<T>()) {
			return nullptr;
		}
		return std::get_if<effectIndex<T>()>(&effect);
	}
	template <typename T>
	[[nodiscard]] const T* effectAs(const Effect &effect) {
		if (effect.index() != effectIndex<T>()) {
			return nullptr;
		}
		return std::get_if<effectIndex<T>()>(&effect);
	}
} // namespace conditions
