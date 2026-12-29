/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "creatures/interactions/chat/channel_presence.hpp"

namespace {
	constexpr uint32_t playerGuid = 7;
	constexpr ChannelKey help { ChannelKind::Configured, 7 };
	constexpr ChannelKey party { ChannelKind::Party, 3 };
	constexpr ChannelKey guild { ChannelKind::Guild, 2 };
	constexpr ChannelKey ownChannel { ChannelKind::Private, 100 };
}

TEST(ChannelPresenceTest, WalksInTheOrderOfTheLogout) {
	ChannelPresence presence;
	presence.add(playerGuid, ownChannel, ChannelTie::Owner);
	presence.add(playerGuid, guild, ChannelTie::Member);
	presence.add(playerGuid, help, ChannelTie::Member);
	presence.add(playerGuid, party, ChannelTie::Member);
	presence.add(playerGuid + 1, { ChannelKind::Configured, 8 }, ChannelTie::Member);

	EXPECT_EQ(presence.getNext(playerGuid, {}), help);
	EXPECT_EQ(presence.getNext(playerGuid, help), party);
	EXPECT_EQ(presence.getNext(playerGuid, party), guild);
	EXPECT_EQ(presence.getNext(playerGuid, guild), ownChannel);
	EXPECT_EQ(presence.getNext(playerGuid, ownChannel), std::nullopt);
}

TEST(ChannelPresenceTest, AWalkContinuesAfterAChannelThatLeft) {
	ChannelPresence presence;
	presence.add(playerGuid, help, ChannelTie::Member);
	presence.add(playerGuid, guild, ChannelTie::Member);
	presence.remove(playerGuid, help, ChannelTie::Member);

	EXPECT_EQ(presence.getNext(playerGuid, help), guild);
}

TEST(ChannelPresenceTest, AChannelStaysUntilItsLastTieEnds) {
	ChannelPresence presence;
	presence.add(playerGuid, ownChannel, ChannelTie::Owner);
	presence.add(playerGuid, ownChannel, ChannelTie::Member);

	presence.remove(playerGuid, ownChannel, ChannelTie::Member);
	EXPECT_EQ(presence.getNext(playerGuid, {}), ownChannel);
	EXPECT_EQ(presence.getOwned(playerGuid), ownChannel);

	presence.remove(playerGuid, ownChannel, ChannelTie::Owner);
	EXPECT_EQ(presence.getNext(playerGuid, {}), std::nullopt);
	EXPECT_EQ(presence.getOwned(playerGuid), std::nullopt);
}

TEST(ChannelPresenceTest, AnInvitationDoesNotMakeAnOwner) {
	ChannelPresence presence;
	presence.add(playerGuid, ownChannel, ChannelTie::Invited);
	EXPECT_EQ(presence.getOwned(playerGuid), std::nullopt);

	// Ending a tie that does not exist changes nothing.
	presence.remove(playerGuid, ownChannel, ChannelTie::Member);
	presence.remove(playerGuid, help, ChannelTie::Member);
	presence.remove(playerGuid + 1, help, ChannelTie::Member);
	EXPECT_EQ(presence.getNext(playerGuid, {}), ownChannel);
}

TEST(ChannelPresenceTest, ReleaseKeepsAPlayerWithTies) {
	ChannelPresence presence;
	presence.release(playerGuid);
	presence.add(playerGuid, help, ChannelTie::Member);
	presence.release(playerGuid);
	EXPECT_EQ(presence.getNext(playerGuid, {}), help);

	presence.remove(playerGuid, help, ChannelTie::Member);
	presence.release(playerGuid);
	EXPECT_EQ(presence.getNext(playerGuid, {}), std::nullopt);
	presence.add(playerGuid, party, ChannelTie::Member);
	EXPECT_EQ(presence.getNext(playerGuid, {}), party);
}
