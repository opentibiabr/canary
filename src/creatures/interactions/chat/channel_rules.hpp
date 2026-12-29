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
	#include <array>
	#include <compare>
	#include <cstddef>
	#include <cstdint>
	#include <optional>

	#include <magic_enum/magic_enum.hpp>
#endif

#include "utils/const.hpp"

// The order is the one in which a player leaves all the channels, see Chat::removeUserFromAllChannels.
enum class ChannelKind : uint8_t {
	// Comes from the XML file.
	Configured,
	Party,
	Guild,
	// Created by a player, who invites others.
	Private,
};

// Finds a channel. What the number means depends on the kind: the id in the XML file, the number of the party, the id of
// the guild, or the id of the private channel.
struct ChannelKey {
	ChannelKind kind = ChannelKind::Configured;
	uint32_t number = 0;

	bool operator==(const ChannelKey &) const = default;
	// By kind and then by number, in one comparison because every search uses it.
	constexpr auto operator<=>(const ChannelKey &other) const {
		return getOrder() <=> other.getOrder();
	}

private:
	[[nodiscard]] constexpr uint64_t getOrder() const {
		return static_cast<uint64_t>(kind) << 32 | number;
	}
};

// Which class the text of a player gets.
enum class SpeechColor : uint8_t {
	AsSent,
	Yellow,
	// Orange above the first level of the guild, yellow for the others.
	ByGuildRank,
};

// Everything about a kind that is only data.
struct ChannelRule {
	ChannelKind kind = ChannelKind::Configured;
	SpeechColor color = SpeechColor::AsSent;
	// All the channels of the kind use this id with the client. Without it, the id is the number of the channel.
	std::optional<uint16_t> sharedId = std::nullopt;
	// It has an owner and guests, and it ends when the owner leaves.
	bool hasOwner = false;
	// Who enters receives the message of the day of the guild.
	bool showsGuildMotd = false;
};

// One row for each kind, in the order of the enum.
inline constexpr std::array channelRules {
	ChannelRule { .kind = ChannelKind::Configured, .color = SpeechColor::AsSent },
	ChannelRule { .kind = ChannelKind::Party, .color = SpeechColor::Yellow, .sharedId = CHANNEL_PARTY },
	ChannelRule { .kind = ChannelKind::Guild, .color = SpeechColor::ByGuildRank, .sharedId = CHANNEL_GUILD, .showsGuildMotd = true },
	ChannelRule { .kind = ChannelKind::Private, .color = SpeechColor::Yellow, .hasOwner = true },
};

[[nodiscard]] constexpr const ChannelRule &getChannelRule(ChannelKind kind) {
	return channelRules[static_cast<size_t>(kind)];
}

// The kind whose channels all use this id with the client.
[[nodiscard]] constexpr std::optional<ChannelKind> getKindOfSharedId(uint16_t channelId) {
	for (const auto &rule : channelRules) {
		if (rule.sharedId == channelId) {
			return rule.kind;
		}
	}
	return std::nullopt;
}

static_assert(channelRules.size() == magic_enum::enum_count<ChannelKind>(), "each kind of channel needs a row");
static_assert(
	[] {
		for (size_t row = 0; row < channelRules.size(); ++row) {
			if (channelRules[row].kind != static_cast<ChannelKind>(row)) {
				return false;
			}
		}
		return true;
	}(),
	"the rows must follow the order of the kinds"
);
