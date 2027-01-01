/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "game/game_definitions.hpp"
#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstddef>
	#include <cstdint>
	#include <optional>
	#include <string>
	#include <utility>
	#include <vector>
#endif

namespace HighscoresPayload {
	constexpr uint8_t MAX_WORLD_TYPES = 5;
	constexpr uint8_t NO_CURRENT_CHARACTER = 0xFF;
	constexpr uint8_t MIN_ENTRIES_PER_PAGE = 5;
	constexpr uint8_t MAX_ENTRIES_PER_PAGE = 30;

	struct Filters {
		std::vector<HighscoreWorldType_t> worldTypes;
		HighscoreBattlEyeType_t battlEyeType = HighscoreBattlEyeType_t::Unspecified;
	};

	struct Request {
		HighscoreType_t type = HIGHSCORE_GETENTRIES;
		uint8_t category = 0;
		uint32_t vocation = 0;
		std::string worldName;
		Filters filters;
		uint16_t page = 1;
		uint8_t entriesPerPage = 0;
	};

	struct ResultMetadata {
		uint8_t currentCharacterIndex = NO_CURRENT_CHARACTER;
		bool showLoyaltyTitle = false;
		HighscoreValueType_t valueType = HighscoreValueType_t::Points;
	};

	[[nodiscard]] constexpr bool isValidType(uint8_t value) {
		return value <= static_cast<uint8_t>(HIGHSCORE_OURRANK);
	}

	[[nodiscard]] constexpr bool isValidWorldType(uint8_t value) {
		return value <= static_cast<uint8_t>(HighscoreWorldType_t::RetroHardcorePvp);
	}

	[[nodiscard]] constexpr bool isValidBattlEyeType(uint8_t value) {
		return value <= static_cast<uint8_t>(HighscoreBattlEyeType_t::Unprotected) || value == static_cast<uint8_t>(HighscoreBattlEyeType_t::Unspecified);
	}

	[[nodiscard]] constexpr uint16_t normalizePage(uint16_t page) {
		return page == 0 ? 1 : page;
	}

	[[nodiscard]] constexpr uint8_t normalizeEntriesPerPage(uint8_t entriesPerPage) {
		return entriesPerPage < MIN_ENTRIES_PER_PAGE
			? MIN_ENTRIES_PER_PAGE
			: (entriesPerPage > MAX_ENTRIES_PER_PAGE ? MAX_ENTRIES_PER_PAGE : entriesPerPage);
	}

	[[nodiscard]] inline std::optional<Filters> readFilters(NetworkMessage &msg) {
		const auto initialPosition = msg.getBufferPosition();
		const auto reject = [&msg, initialPosition]() -> std::optional<Filters> {
			msg.setBufferPosition(initialPosition);
			return std::nullopt;
		};

		if (!msg.canRead(sizeof(uint8_t))) {
			return reject();
		}

		const auto worldTypeCount = msg.getByte(true);
		if (worldTypeCount > MAX_WORLD_TYPES || !msg.canRead(static_cast<int32_t>(worldTypeCount) + sizeof(uint8_t))) {
			return reject();
		}

		Filters filters;
		filters.worldTypes.reserve(worldTypeCount);
		for (uint8_t index = 0; index < worldTypeCount; ++index) {
			const auto rawWorldType = msg.getByte(true);
			if (!isValidWorldType(rawWorldType)) {
				return reject();
			}
			filters.worldTypes.emplace_back(static_cast<HighscoreWorldType_t>(rawWorldType));
		}

		const auto rawBattlEyeType = msg.getByte(true);
		if (!isValidBattlEyeType(rawBattlEyeType)) {
			return reject();
		}
		filters.battlEyeType = static_cast<HighscoreBattlEyeType_t>(rawBattlEyeType);
		return filters;
	}

	[[nodiscard]] inline std::optional<Request> readRequest(NetworkMessage &msg) {
		const auto initialPosition = msg.getBufferPosition();
		const auto reject = [&msg, initialPosition]() -> std::optional<Request> {
			msg.setBufferPosition(initialPosition);
			return std::nullopt;
		};

		if (!msg.canRead(sizeof(uint8_t) * 2 + sizeof(uint32_t) + sizeof(uint16_t))) {
			return reject();
		}

		const auto rawType = msg.getByte(true);
		if (!isValidType(rawType)) {
			return reject();
		}

		Request request {
			.type = static_cast<HighscoreType_t>(rawType),
			.category = msg.getByte(true),
			.vocation = msg.get<uint32_t>(),
		};

		const auto worldNameLength = msg.get<uint16_t>();
		if (!msg.canRead(worldNameLength)) {
			return reject();
		}
		request.worldName.reserve(worldNameLength);
		for (uint16_t index = 0; index < worldNameLength; ++index) {
			request.worldName.push_back(static_cast<char>(msg.getByte(true)));
		}

		auto filters = readFilters(msg);
		if (!filters) {
			return reject();
		}
		request.filters = std::move(*filters);

		if (request.type == HIGHSCORE_GETENTRIES) {
			if (!msg.canRead(sizeof(uint16_t))) {
				return reject();
			}
			request.page = msg.get<uint16_t>();
		}

		if (!msg.canRead(sizeof(uint8_t))) {
			return reject();
		}
		request.entriesPerPage = msg.getByte(true);
		if (msg.canRead(1)) {
			return reject();
		}

		return request;
	}

	[[nodiscard]] inline bool writeFilters(NetworkMessage &msg, const std::vector<HighscoreWorldType_t> &worldTypes, HighscoreBattlEyeType_t battlEyeType) {
		if (worldTypes.size() > MAX_WORLD_TYPES || !isValidBattlEyeType(static_cast<uint8_t>(battlEyeType))) {
			return false;
		}
		for (const auto worldType : worldTypes) {
			if (!isValidWorldType(static_cast<uint8_t>(worldType))) {
				return false;
			}
		}

		msg.addByte(static_cast<uint8_t>(worldTypes.size()));
		for (const auto worldType : worldTypes) {
			msg.addByte(static_cast<uint8_t>(worldType));
		}
		msg.addByte(static_cast<uint8_t>(battlEyeType));
		return true;
	}

	template <typename CharacterRange>
	[[nodiscard]] ResultMetadata deriveResultMetadata(const CharacterRange &characters, uint32_t currentCharacterId, HighscoreValueType_t valueType) {
		ResultMetadata metadata {
			.valueType = valueType,
		};

		size_t index = 0;
		for (const auto &character : characters) {
			if (character.id == currentCharacterId && index < NO_CURRENT_CHARACTER) {
				metadata.currentCharacterIndex = static_cast<uint8_t>(index);
			}
			metadata.showLoyaltyTitle = metadata.showLoyaltyTitle || !character.loyaltyTitle.empty();
			++index;
		}
		return metadata;
	}

	inline void writeResultMetadata(NetworkMessage &msg, const ResultMetadata &metadata) {
		msg.addByte(metadata.currentCharacterIndex);
		msg.addByte(metadata.showLoyaltyTitle);
		msg.addByte(static_cast<uint8_t>(metadata.valueType));
	}
}
