/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

#include "enums/player_cyclopedia.hpp"
#include "game/movement/position.hpp"
#include "server/network/message/networkmessage.hpp"

/**
 * Layouts read from the official 15.32.fc9100 client: opcodes 0xDB (client to server) and 0xDD (server to client).
 */
namespace CyclopediaMapPayload {
	// The Character Bazaar (0x76 and 0x80) and the Cyclopedia map are confirmed on this build only.
	inline constexpr std::string_view confirmedClientBuild = "15.32.fc9100";

	[[nodiscard]] constexpr bool isConfirmedClientBuild(std::string_view versionString) {
		return versionString.starts_with(confirmedClientBuild);
	}

	enum class Action : uint8_t {
		ResetViewpoints = 0,
		DonateArea = 1,
		// New in the 15.32 client: sent when a subarea is selected. The window waits for a SetDiscoveryArea answer.
		RetrieveSubareaProgress = 2,
	};

	struct ActionRequest {
		Action action = Action::ResetViewpoints;
		uint16_t areaId = 0;
		uint32_t amount = 0;
	};

	struct Viewpoint {
		Position position;
		bool found = false;
	};

	// Accepts only a complete body with nothing after it.
	[[nodiscard]] inline std::optional<ActionRequest> readAction(NetworkMessage &msg) {
		if (msg.getUnreadBytes() < 1) {
			return std::nullopt;
		}
		const auto action = msg.getByte(true);
		if (action > static_cast<uint8_t>(Action::RetrieveSubareaProgress)) {
			return std::nullopt;
		}

		ActionRequest request { .action = static_cast<Action>(action) };
		const bool isDonation = request.action == Action::DonateArea;
		const size_t bodySize = sizeof(uint16_t) + (isDonation ? sizeof(uint32_t) : 0);
		if (msg.getUnreadBytes() != bodySize) {
			return std::nullopt;
		}
		request.areaId = msg.get<uint16_t>();
		if (isDonation) {
			request.amount = msg.get<uint32_t>();
		}
		return request;
	}

	/**
	 * @param isExploring True replaces the area the client explores and redraws its points. False only stores the
	 * progress of the subarea, which is the answer for any other selected subarea.
	 * @param total Points of the subarea, hidden ones included. Only known points go in the list.
	 */
	inline void writeDiscoveryArea(NetworkMessage &msg, uint16_t areaId, bool isExploring, uint8_t total, std::span<const Viewpoint> points) {
		const auto count = static_cast<uint8_t>(std::min<size_t>(points.size(), std::numeric_limits<uint8_t>::max()));
		msg.addByte(0xDD);
		msg.addByte(static_cast<uint8_t>(CyclopediaMapData_t::SetDiscoveryArea));
		msg.add<uint16_t>(areaId);
		msg.addByte(isExploring ? 0x01 : 0x00);
		msg.addByte(total);
		msg.addByte(count);
		for (const auto &point : points.first(count)) {
			msg.addPosition(point.position);
			msg.addByte(point.found ? 0x01 : 0x00);
		}
	}
}
