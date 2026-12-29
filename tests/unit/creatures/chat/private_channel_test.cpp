/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "chat_test_fixture.hpp"

TEST_F(ChatTest, APremiumPlayerCreatesOnePrivateChannel) {
	const auto owner = createPremiumPlayer(1, "Owner");
	EXPECT_EQ(g_chat().getPrivateChannel(owner), nullptr);

	const auto channel = g_chat().createPrivateChannel(owner);
	ASSERT_NE(channel, nullptr);
	EXPECT_EQ(channel->getId(), 100);
	EXPECT_EQ(channel->getName(), "Owner's Channel");
	EXPECT_FALSE(channel->isPublicChannel());
	EXPECT_TRUE(channel->isOwner(owner->getGUID()));
	ASSERT_NE(channel->getInvitedUsers(), nullptr);
	EXPECT_TRUE(channel->getInvitedUsers()->empty());
	EXPECT_EQ(g_chat().getPrivateChannel(owner), channel);

	EXPECT_TRUE(channel->hasUser(owner));

	EXPECT_EQ(g_chat().createPrivateChannel(owner), nullptr);
	EXPECT_EQ(g_chat().createPrivateChannel(createPlayer(2, "Free")), nullptr);
}

TEST_F(ChatTest, APrivateChannelTakesTheLowestFreeId) {
	const auto first = createPremiumPlayer(1, "First");
	const auto second = createPremiumPlayer(2, "Second");
	const auto third = createPremiumPlayer(3, "Third");
	for (const auto &player : { first, second, third }) {
		ASSERT_NE(g_chat().createPrivateChannel(player), nullptr);
	}
	EXPECT_EQ(g_chat().getPrivateChannel(third)->getId(), 102);

	EXPECT_TRUE(g_chat().removeUserFromChannel(second, 101));
	const auto channel = g_chat().createPrivateChannel(second);
	ASSERT_NE(channel, nullptr);
	EXPECT_EQ(channel->getId(), 101);

	EXPECT_TRUE(g_chat().removeUserFromChannel(first, 100));
	const auto fourth = g_chat().createPrivateChannel(createPremiumPlayer(4, "Fourth"));
	ASSERT_NE(fourth, nullptr);
	EXPECT_EQ(fourth->getId(), 100);
}

TEST_F(ChatTest, ThePrivateIdsEndAt9999) {
	// One object with a new id from the database for each channel, because this many players would take long to create.
	const auto player = createPremiumPlayer(1, "Owner");
	std::shared_ptr<ChatChannel> last;
	for (uint32_t id = 100; id <= 9999; ++id) {
		player->setGUID(id);
		last = g_chat().createPrivateChannel(player);
		ASSERT_NE(last, nullptr) << id;
	}
	EXPECT_EQ(last->getId(), 9999);

	player->setGUID(10000);
	EXPECT_EQ(g_chat().createPrivateChannel(player), nullptr);
}

TEST_F(ChatTest, OnlyTheOwnerAndTheInvitedUseAPrivateChannel) {
	const auto owner = createPremiumPlayer(2, "Owner");
	const auto guest = createPlayer(1, "Guest");
	const auto channel = g_chat().createPrivateChannel(owner);
	ASSERT_NE(channel, nullptr);
	EXPECT_EQ(g_chat().getChannel(owner, 100), channel);
	EXPECT_EQ(g_chat().addUserToChannel(guest, 100), nullptr);

	channel->invitePlayer(owner, guest);
	EXPECT_EQ(takePackets(guest), Packets({ "text 34 Owner invites you to their private chat channel." }));
	EXPECT_EQ(takePackets(owner), Packets({ "text 34 Guest has been invited.", "invite 100 Guest" }));
	EXPECT_FALSE(channel->hasUser(guest));

	// The second invitation does nothing.
	channel->invitePlayer(owner, guest);
	EXPECT_EQ(takePackets(guest), Packets {});
	EXPECT_EQ(takePackets(owner), Packets {});

	EXPECT_EQ(g_chat().addUserToChannel(guest, 100), channel);
	EXPECT_EQ(takePackets(owner), Packets({ "join 100 Guest" }));

	// The members are in the order of their id, not in the order in which they entered.
	const auto &members = channel->getUsers();
	ASSERT_EQ(members.size(), 2U);
	EXPECT_EQ(members.begin()->second, guest);
}

TEST_F(ChatTest, ExcludingTakesTheGuestOut) {
	const auto owner = createPremiumPlayer(1, "Owner");
	const auto member = createPlayer(2, "Member");
	const auto absent = createPlayer(3, "Absent");
	const auto stranger = createPlayer(4, "Stranger");
	const auto channel = g_chat().createPrivateChannel(owner);
	ASSERT_NE(channel, nullptr);
	channel->invitePlayer(owner, member);
	channel->invitePlayer(owner, absent);
	ASSERT_NE(g_chat().addUserToChannel(member, 100), nullptr);
	for (const auto &player : { owner, member, absent }) {
		(void)takePackets(player);
	}

	channel->excludePlayer(owner, member);
	EXPECT_EQ(takePackets(owner), Packets({ "leave 100 Member", "text 34 Member has been excluded.", "exclude 100 Member" }));
	EXPECT_EQ(takePackets(member), Packets({ "close 100" }));
	EXPECT_EQ(g_chat().addUserToChannel(member, 100), nullptr);

	// Who never opened the channel also receives the close packet.
	channel->excludePlayer(owner, absent);
	EXPECT_EQ(takePackets(owner), Packets({ "text 34 Absent has been excluded.", "exclude 100 Absent" }));
	EXPECT_EQ(takePackets(absent), Packets({ "close 100" }));

	channel->excludePlayer(owner, stranger);
	EXPECT_EQ(takePackets(owner), Packets {});
	EXPECT_EQ(takePackets(stranger), Packets {});
}

TEST_F(ChatTest, AGuestWhoClosesStaysInvited) {
	const auto owner = createPremiumPlayer(1, "Owner");
	const auto guest = createPlayer(2, "Guest");
	const auto channel = g_chat().createPrivateChannel(owner);
	ASSERT_NE(channel, nullptr);
	channel->invitePlayer(owner, guest);
	ASSERT_NE(g_chat().addUserToChannel(guest, 100), nullptr);
	(void)takePackets(owner);

	EXPECT_TRUE(g_chat().removeUserFromChannel(guest, 100));
	EXPECT_EQ(takePackets(owner), Packets({ "leave 100 Guest" }));
	EXPECT_EQ(g_chat().addUserToChannel(guest, 100), channel);
}

TEST_F(ChatTest, APrivateChannelEndsWhenTheOwnerCloses) {
	const auto owner = createPremiumPlayer(1, "Owner");
	const auto guest = createPlayer(2, "Guest");
	std::weak_ptr<ChatChannel> weakChannel;
	{
		const auto channel = g_chat().createPrivateChannel(owner);
		ASSERT_NE(channel, nullptr);
		channel->invitePlayer(owner, guest);
		ASSERT_NE(g_chat().addUserToChannel(guest, 100), nullptr);
		weakChannel = channel;
	}
	(void)takePackets(owner);
	(void)takePackets(guest);

	EXPECT_TRUE(g_chat().removeUserFromChannel(owner, 100));
	EXPECT_EQ(takePackets(owner), Packets {});
	EXPECT_EQ(takePackets(guest), Packets({ "leave 100 Owner", "close 100" }));
	EXPECT_TRUE(weakChannel.expired());

	// The invitation does not pass to the next channel with the same id.
	ASSERT_NE(g_chat().createPrivateChannel(owner), nullptr);
	EXPECT_EQ(g_chat().addUserToChannel(guest, 100), nullptr);
	EXPECT_EQ(getListedIds(guest), std::vector<uint16_t> {});
}

TEST_F(ChatTest, AnIdOfTheFileHidesThePrivateChannel) {
	const auto owner = createPremiumPlayer(1, "Owner");
	const auto channel = g_chat().createPrivateChannel(owner);
	ASSERT_NE(channel, nullptr);

	writeScript("refuse.lua", "function canJoin(player) return false end");
	writeChannels(R"(<channel id="100" name="Hundred" script="refuse.lua" />)");
	ASSERT_TRUE(g_chat().load());
	EXPECT_EQ(g_chat().getChannel(owner, 100), nullptr);
	EXPECT_EQ(g_chat().getPrivateChannel(owner), channel);
}

TEST_F(ChatTest, AChannelOfTheFileCanTakeThePlaceOfTheOffer) {
	writeScript("refuse.lua", "function canJoin(player) return false end");
	writeChannels(R"(<channel id="65535" name="Taken" />)");
	ASSERT_TRUE(g_chat().load());
	const auto player = createPremiumPlayer(1, "Player");
	EXPECT_EQ(g_chat().createPrivateChannel(player), nullptr);
	EXPECT_EQ(g_chat().getPrivateChannel(player), nullptr);

	// Who cannot use that channel can create one.
	writeChannels(R"(<channel id="65535" name="Taken" script="refuse.lua" />)");
	ASSERT_TRUE(g_chat().load());
	EXPECT_NE(g_chat().createPrivateChannel(player), nullptr);
}
