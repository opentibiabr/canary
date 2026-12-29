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
	struct LookEffect {
		static constexpr bool needsCreature = true;

		Outfit_t m_look;
		std::string m_monsterName;
		// The look was found by the name of the monster, it was not given.
		bool m_lookFromMonster = false;

		void setLook(const Outfit_t &newLook) {
			m_look = newLook;
			m_lookFromMonster = false;
		}
		[[nodiscard]] bool hasGivenLook() const {
			return !m_lookFromMonster && (m_look.lookType != 0 || m_look.lookTypeEx != 0);
		}

		bool start(const EffectContext &context);
		void end(const EffectContext &context) const;
		void restore(const EffectContext &context) const;
		bool admit(const EffectContext &context, const Condition &other, const LookEffect &from);
		void renew(const EffectContext &context, const Condition &other, const LookEffect &from);

		template <typename Self, typename Owner, typename Archive>
		static void saved(Self &self, Owner &, Archive &archive) {
			archive.record(CONDITIONATTR_OUTFIT, [&self](const auto &field) { eachSavedPart(self.m_look, field); });
		}

	private:
		// The parts of the look in the order in which they are saved.
		template <typename Look, typename Field>
		static void eachSavedPart(Look &look, const Field &field) {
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
		}

		void show(const EffectContext &context) const;
		[[nodiscard]] bool bringsNewMonster(const LookEffect &from) const {
			return !from.m_monsterName.empty() && from.m_monsterName != m_monsterName;
		}
		void useMonster(const std::string &name, const Outfit_t &monsterLook);
		void useGivenLook(const Outfit_t &newLook);
	};
} // namespace conditions
