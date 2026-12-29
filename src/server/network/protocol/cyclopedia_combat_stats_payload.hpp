/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <optional>
#endif

namespace CyclopediaCombatStatsProtocol {
	// Page 0x02 is the historical combined layout from before 14.10. No
	// registered profile implements its serializer; 15.30 uses split pages.
	constexpr uint8_t LEGACY_COMBINED_PAGE = 0x02;
	constexpr uint8_t OFFENCE_PAGE = 0x0D;
	constexpr uint8_t DEFENCE_PAGE = 0x0E;
	constexpr uint8_t MISC_PAGE = 0x0F;

	[[nodiscard]] constexpr bool isSplitPage(uint8_t page) {
		return page == OFFENCE_PAGE || page == DEFENCE_PAGE || page == MISC_PAGE;
	}

	[[nodiscard]] constexpr bool canDispatchPage(uint8_t page, bool hasCurrentPayload) {
		if (page == LEGACY_COMBINED_PAGE) {
			return false;
		}

		return !isSplitPage(page) || hasCurrentPayload;
	}

	struct Critical {
		double total = 0;
		double base = 0;
		double equipment = 0;
		double imbuement = 0;
		double wheel = 0;
		double concoction = 0;
		// The official client reads a seventh value, from event bonuses, on critical
		// hit chance only. Leave it empty for critical damage and for OTClient.
		std::optional<double> eventBonus;
	};

	struct Leech {
		double total = 0;
		double equipment = 0;
		double imbuement = 0;
		double wheel = 0;
		double eventBonus = 0;
	};

	struct Onslaught {
		double total = 0;
		double equipment = 0;
		double amplification = 0;
		double eventBonus = 0;
	};

	struct Dodge {
		double total = 0;
		double equipment = 0;
		double amplification = 0;
		double eventBonus = 0;
		double skillWheel = 0;
	};

	struct Mitigation {
		double total = 0;
		double equipment = 0;
		double defence = 0;
		double skill = 0;
		double skillWheel = 0;
	};

	struct Momentum {
		double total = 0;
		double equipment = 0;
		double amplification = 0;
		double skillWheel = 0;
		double eventBonus = 0;
	};

	// The official 15.32 client reads the equipment value before the amplification one.
	struct Transcendence {
		double total = 0;
		double equipment = 0;
		double amplification = 0;
		double eventBonus = 0;
	};

	struct Amplification {
		double total = 0;
		double equipment = 0;
		double eventBonus = 0;
	};

	inline void write(NetworkMessage &msg, const Critical &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.base);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.imbuement);
		msg.addDouble(stats.wheel);
		msg.addDouble(stats.concoction);
		if (stats.eventBonus) {
			msg.addDouble(*stats.eventBonus);
		}
	}

	inline void write(NetworkMessage &msg, const Leech &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.imbuement);
		msg.addDouble(stats.wheel);
		msg.addDouble(stats.eventBonus);
	}

	inline void write(NetworkMessage &msg, const Onslaught &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.amplification);
		msg.addDouble(stats.eventBonus);
	}

	inline void write(NetworkMessage &msg, const Dodge &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.amplification);
		msg.addDouble(stats.eventBonus);
		msg.addDouble(stats.skillWheel);
	}

	inline void write(NetworkMessage &msg, const Mitigation &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.defence);
		msg.addDouble(stats.skill);
		msg.addDouble(stats.skillWheel);
	}

	inline void write(NetworkMessage &msg, const Momentum &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.amplification);
		msg.addDouble(stats.skillWheel);
		msg.addDouble(stats.eventBonus);
	}

	inline void write(NetworkMessage &msg, const Transcendence &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.amplification);
		msg.addDouble(stats.eventBonus);
	}

	inline void write(NetworkMessage &msg, const Amplification &stats) {
		msg.addDouble(stats.total);
		msg.addDouble(stats.equipment);
		msg.addDouble(stats.eventBonus);
	}
}
