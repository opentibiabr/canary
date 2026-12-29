/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/effect_context.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <optional>
	#include <string>
#endif

namespace conditions {
	// Changes the look of the creature to a given look or to the look of a monster.
	struct LookEffect : EffectDefaults {
		static constexpr bool needsCreature = true;

		Outfit_t look;
		std::string monsterName;
		// The look was found by the name of the monster, it was not given.
		bool lookFromMonster = false;

		void setLook(const Outfit_t &newLook) {
			look = newLook;
			lookFromMonster = false;
		}
		[[nodiscard]] bool hasGivenLook() const {
			return !lookFromMonster && (look.lookType != 0 || look.lookTypeEx != 0);
		}

		bool start(const EffectContext &context);
		void end(const EffectContext &context) const;
		void restore(const EffectContext &context) const;
		bool admit(const EffectContext &context, const Condition &other, const LookEffect &from);
		void renew(const EffectContext &context, const Condition &other, const LookEffect &from);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &, Archive &archive) {
			archive.record(CONDITIONATTR_OUTFIT, [&](auto &&field) {
				auto &look = self.look;
				uint8_t unused = 0;
				field(look.lookType);
				field(look.lookTypeEx);
				field(look.lookMount);
				field(look.lookHead);
				field(look.lookBody);
				field(look.lookLegs);
				field(look.lookFeet);
				field(look.lookAddons);
				field(look.lookMountHead);
				field(look.lookMountBody);
				field(look.lookMountLegs);
				field(look.lookMountFeet);
				field(unused);
				field(look.lookFamiliarsType);
				field(look.lookWing);
				field(look.lookAura);
				field(look.lookEffect);
				field(look.lookShader);
			});
		}

	private:
		void show(const EffectContext &context) const;
		[[nodiscard]] bool bringsNewMonster(const LookEffect &from) const {
			return !from.monsterName.empty() && from.monsterName != monsterName;
		}
		void useMonster(const std::string &name, const Outfit_t &monsterLook);
		void useGivenLook(const Outfit_t &newLook);
	};
} // namespace conditions
