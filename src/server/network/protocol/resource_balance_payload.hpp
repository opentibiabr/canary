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
#include "server/network/protocol/protocol_profile.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
	#include <cstddef>
	#include <limits>
	#include <optional>
#endif

namespace ResourceBalancePayload {
	inline constexpr uint8_t REQUEST_OPCODE = 0xED;
	inline constexpr uint8_t RESPONSE_OPCODE = 0xEE;

	enum class RequestMode : uint8_t {
		FullSnapshot,
		SelectedResource,
	};

	enum class Source : uint8_t {
		Bank,
		InventoryMoney,
		PreyCards,
		TaskHunting,
		Charm,
		MinorCharm,
		MaxCharm,
		MaxMinorCharm,
		ForgeDust,
		ForgeSliver,
		ForgeCore,
		LunarAscensionOrb,
		LesserGems,
		RegularGems,
		GreaterGems,
		LesserFragment,
		GreaterFragment,
		BountyPoints,
		SoulSeals,
	};

	struct SelectedRequest {
		uint8_t resourceType = 0;
		Source source = Source::Bank;
	};

	[[nodiscard]] inline RequestMode requestMode(const ProtocolProfile* profile) {
		return profile && profile->hasFeature(ProtocolFeature::SelectedResourceBalanceRequest)
			? RequestMode::SelectedResource
			: RequestMode::FullSnapshot;
	}

	[[nodiscard]] constexpr std::optional<SelectedRequest> decodeSelectedRequest(uint8_t resourceType) {
		switch (resourceType) {
			case RESOURCE_BANK:
				return SelectedRequest { resourceType, Source::Bank };
			case RESOURCE_INVENTORY_MONEY:
				return SelectedRequest { resourceType, Source::InventoryMoney };
			case RESOURCE_PREY_CARDS:
				return SelectedRequest { resourceType, Source::PreyCards };
			case RESOURCE_TASK_HUNTING:
				return SelectedRequest { resourceType, Source::TaskHunting };
			case RESOURCE_CHARM:
				return SelectedRequest { resourceType, Source::Charm };
			case RESOURCE_MINOR_CHARM:
				return SelectedRequest { resourceType, Source::MinorCharm };
			case RESOURCE_MAX_CHARM:
				return SelectedRequest { resourceType, Source::MaxCharm };
			case RESOURCE_MAX_MINOR_CHARM:
				return SelectedRequest { resourceType, Source::MaxMinorCharm };
			case RESOURCE_FORGE_DUST:
				return SelectedRequest { resourceType, Source::ForgeDust };
			case RESOURCE_FORGE_SLIVER:
				return SelectedRequest { resourceType, Source::ForgeSliver };
			case RESOURCE_FORGE_CORES:
				return SelectedRequest { resourceType, Source::ForgeCore };
			case RESOURCE_LUNAR_ASCENSION_ORB:
				return SelectedRequest { resourceType, Source::LunarAscensionOrb };
			case RESOURCE_LESSER_GEMS:
				return SelectedRequest { resourceType, Source::LesserGems };
			case RESOURCE_REGULAR_GEMS:
				return SelectedRequest { resourceType, Source::RegularGems };
			case RESOURCE_GREATER_GEMS:
				return SelectedRequest { resourceType, Source::GreaterGems };
			case RESOURCE_LESSER_FRAGMENT:
				return SelectedRequest { resourceType, Source::LesserFragment };
			case RESOURCE_GREATER_FRAGMENT:
				return SelectedRequest { resourceType, Source::GreaterFragment };
			case RESOURCE_BOUNTY_POINTS:
				return SelectedRequest { resourceType, Source::BountyPoints };
			case RESOURCE_SOULSEALS:
				return SelectedRequest { resourceType, Source::SoulSeals };
			default:
				return std::nullopt;
		}
	}

	/**
	 * Reads the complete 15.30 request body. A malformed body leaves the cursor
	 * unchanged so callers cannot accidentally act on a partial selector.
	 */
	[[nodiscard]] inline std::optional<SelectedRequest> readSelectedRequest(NetworkMessage &msg) {
		const auto initialPosition = msg.getBufferPosition();
		if (!msg.canRead(1)) {
			return std::nullopt;
		}

		const auto resourceType = msg.getByte(true);
		const auto request = decodeSelectedRequest(resourceType);
		if (!request || msg.canRead(1)) {
			msg.setBufferPosition(initialPosition);
			return std::nullopt;
		}

		return request;
	}

	enum class ValueWidth : uint8_t {
		U32,
		U64,
	};

	[[nodiscard]] constexpr ValueWidth valueWidth(uint8_t resourceType, bool currentPayload) {
		if (!currentPayload) {
			return ValueWidth::U64;
		}

		switch (resourceType) {
			case RESOURCE_CHARM:
			case RESOURCE_MINOR_CHARM:
			case RESOURCE_MAX_CHARM:
			case RESOURCE_MAX_MINOR_CHARM:
			case RESOURCE_NPC_TRADE_QUEST_FLAG_CURRENCY:
			case RESOURCE_UNSPENT_SKILL_POINTS:
			case RESOURCE_BOUNTY_POINTS:
			case RESOURCE_SOULSEALS:
				return ValueWidth::U32;
			default:
				return ValueWidth::U64;
		}
	}

	[[nodiscard]] inline bool writeResponse(NetworkMessage &msg, uint8_t resourceType, uint64_t value, ValueWidth width) {
		const size_t valueSize = width == ValueWidth::U32 ? sizeof(uint32_t) : sizeof(uint64_t);
		if (!msg.canAdd(sizeof(uint8_t) * 2 + valueSize)) {
			return false;
		}

		msg.addByte(RESPONSE_OPCODE);
		msg.addByte(resourceType);
		if (width == ValueWidth::U32) {
			msg.add<uint32_t>(static_cast<uint32_t>(std::min<uint64_t>(value, std::numeric_limits<uint32_t>::max())));
		} else {
			msg.add<uint64_t>(value);
		}
		return true;
	}

	[[nodiscard]] inline uint32_t sanitizeStoredU32(double value) {
		if (std::isnan(value) || value <= 0.0) {
			return 0;
		}

		constexpr auto maximum = std::numeric_limits<uint32_t>::max();
		if (value >= static_cast<double>(maximum)) {
			return maximum;
		}
		return static_cast<uint32_t>(value);
	}
}
