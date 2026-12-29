/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "chat_test_fixture.hpp"

TEST_F(ChatTest, TheGuildIdMeansTheGuildOfThePlayer) {
	const auto knight = createPlayer(1, "Knight");
	const auto friendOfKnight = createPlayer(2, "Friend");
	const auto stranger = createPlayer(3, "Stranger");
	const auto loner = createPlayer(4, "Loner");
	const auto guild = createGuild(10, "Red");
	knight->setGuild(guild);
	friendOfKnight->setGuild(guild);
	stranger->setGuild(createGuild(11, "Blue"));

	EXPECT_EQ(g_chat().getGuildChannelById(10), nullptr);
	EXPECT_EQ(g_chat().getChannel(knight, CHANNEL_GUILD), nullptr);

	const auto channel = g_chat().addUserToChannel(knight, CHANNEL_GUILD);
	ASSERT_NE(channel, nullptr);
	EXPECT_EQ(channel->getId(), CHANNEL_GUILD);
	EXPECT_EQ(channel->getName(), "Red");
	EXPECT_FALSE(channel->isPublicChannel());
	EXPECT_EQ(channel->getInvitedUsers(), nullptr);
	EXPECT_EQ(g_chat().getGuildChannelById(10), channel);
	EXPECT_EQ(g_chat().addUserToChannel(friendOfKnight, CHANNEL_GUILD), channel);

	const auto otherChannel = g_chat().addUserToChannel(stranger, CHANNEL_GUILD);
	ASSERT_NE(otherChannel, nullptr);
	EXPECT_NE(otherChannel, channel);
	EXPECT_EQ(g_chat().addUserToChannel(loner, CHANNEL_GUILD), nullptr);
}

TEST_F(ChatTest, OnlyTheGuildChannelSchedulesTheMessageOfTheDay) {
	const auto player = createPlayer(1, "Knight");
	const auto guild = createGuild(10, "Red");
	player->setGuild(guild);
	player->setParty(std::make_shared<Party>());
	writeChannels(R"(<channel id="4" name="Four" />)");
	ASSERT_TRUE(g_chat().load());
	const auto before = countScheduledMotds();

	// Without a message there is nothing to send.
	ASSERT_NE(g_chat().addUserToChannel(player, CHANNEL_GUILD), nullptr);
	EXPECT_EQ(countScheduledMotds(), before);
	ASSERT_TRUE(g_chat().removeUserFromChannel(player, CHANNEL_GUILD));

	guild->setMotd("Hunt at eight.");
	ASSERT_NE(g_chat().addUserToChannel(player, CHANNEL_PARTY), nullptr);
	ASSERT_NE(g_chat().addUserToChannel(player, 4), nullptr);
	EXPECT_EQ(countScheduledMotds(), before);
	ASSERT_NE(g_chat().addUserToChannel(player, CHANNEL_GUILD), nullptr);
	EXPECT_EQ(countScheduledMotds(), before + 1);
}

TEST_F(ChatTest, TheGuildChannelStaysWithoutMembers) {
	const auto player = createPlayer(1, "Knight");
	player->setGuild(createGuild(10, "Red"));
	const auto channel = g_chat().addUserToChannel(player, CHANNEL_GUILD);
	ASSERT_NE(channel, nullptr);

	EXPECT_TRUE(g_chat().removeUserFromChannel(player, CHANNEL_GUILD));
	EXPECT_EQ(g_chat().getGuildChannelById(10), channel);
	EXPECT_EQ(g_chat().addUserToChannel(player, CHANNEL_GUILD), channel);
}

TEST_F(ChatTest, ThePartyIdMeansThePartyOfThePlayer) {
	const auto leader = createPlayer(1, "Leader");
	const auto other = createPlayer(2, "Other");
	const auto loner = createPlayer(3, "Loner");
	const auto party = std::make_shared<Party>();
	const auto otherParty = std::make_shared<Party>();
	EXPECT_NE(party->getNumber(), otherParty->getNumber());
	leader->setParty(party);
	other->setParty(otherParty);

	const auto channel = g_chat().addUserToChannel(leader, CHANNEL_PARTY);
	ASSERT_NE(channel, nullptr);
	EXPECT_EQ(channel->getId(), CHANNEL_PARTY);
	EXPECT_EQ(channel->getName(), "Party");

	const auto otherChannel = g_chat().addUserToChannel(other, CHANNEL_PARTY);
	ASSERT_NE(otherChannel, nullptr);
	EXPECT_NE(otherChannel, channel);
	EXPECT_EQ(g_chat().addUserToChannel(loner, CHANNEL_PARTY), nullptr);
}

TEST_F(ChatTest, ThePartyChannelDoesNotKeepTheParty) {
	const auto player = createPlayer(1, "Leader");
	auto party = std::make_shared<Party>();
	const std::weak_ptr<Party> weakParty = party;
	const auto number = party->getNumber();
	player->setParty(std::move(party));
	std::weak_ptr<ChatChannel> weakChannel = g_chat().addUserToChannel(player, CHANNEL_PARTY);
	ASSERT_FALSE(weakChannel.expired());

	player->setParty(nullptr);
	EXPECT_TRUE(weakParty.expired());

	EXPECT_FALSE(weakChannel.expired());
	g_chat().deletePartyChannel(number);
	EXPECT_TRUE(weakChannel.expired());
}

TEST_F(ChatTest, TheEndOfAPartyChannelIsSilent) {
	const auto leader = createPlayer(1, "Leader");
	const auto member = createPlayer(2, "Member");
	const auto party = std::make_shared<Party>();
	leader->setParty(party);
	member->setParty(party);
	ASSERT_NE(g_chat().addUserToChannel(leader, CHANNEL_PARTY), nullptr);
	ASSERT_NE(g_chat().addUserToChannel(member, CHANNEL_PARTY), nullptr);
	(void)takePackets(leader);

	g_chat().deletePartyChannel(party->getNumber());
	EXPECT_EQ(g_chat().getChannel(leader, CHANNEL_PARTY), nullptr);
	EXPECT_EQ(takePackets(leader), Packets {});
	EXPECT_EQ(takePackets(member), Packets {});

	// The members can enter the next channel of the same party.
	EXPECT_NE(g_chat().addUserToChannel(member, CHANNEL_PARTY), nullptr);
}

TEST_F(ChatTest, ClosingThePartyTabTellsTheOthersFirst) {
	const auto leader = createPlayer(1, "Leader");
	const auto member = createPlayer(2, "Member");
	const auto party = std::make_shared<Party>();
	leader->setParty(party);
	member->setParty(party);
	ASSERT_NE(g_chat().addUserToChannel(leader, CHANNEL_PARTY), nullptr);
	ASSERT_NE(g_chat().addUserToChannel(member, CHANNEL_PARTY), nullptr);
	(void)takePackets(leader);

	member->sendClosePrivate(CHANNEL_PARTY);
	EXPECT_EQ(takePackets(leader), Packets({ "leave 1 Member" }));
	EXPECT_EQ(takePackets(member), Packets({ "close 1" }));
}

TEST_F(ChatTest, MembersSeeWhoEntersAndLeaves) {
	writeChannels(R"(<channel id="4" name="Closed" /><channel id="5" name="Open" public="1" />)");
	ASSERT_TRUE(g_chat().load());
	const auto first = createPlayer(1, "First");
	const auto second = createPlayer(2, "Second");

	for (const uint16_t channelId : { 4, 5 }) {
		ASSERT_NE(g_chat().addUserToChannel(first, channelId), nullptr);
		ASSERT_NE(g_chat().addUserToChannel(second, channelId), nullptr);
		// Opening again a channel that is open does nothing.
		EXPECT_EQ(g_chat().addUserToChannel(second, channelId), nullptr);
		EXPECT_TRUE(g_chat().removeUserFromChannel(second, channelId));
		EXPECT_FALSE(g_chat().removeUserFromChannel(second, channelId));
	}

	EXPECT_EQ(takePackets(first), Packets({ "join 4 Second", "leave 4 Second" }));
	EXPECT_EQ(takePackets(second), Packets {});
}

TEST_F(ChatTest, EachKindChoosesTheTextClass) {
	writeChannels(R"(<channel id="4" name="Open" />)");
	ASSERT_TRUE(g_chat().load());
	const auto player = createPremiumPlayer(1, "Knight");
	const auto guild = createGuild(10, "Red");
	player->setGuild(guild);
	player->setParty(std::make_shared<Party>());
	for (const uint16_t channelId : { CHANNEL_GUILD, CHANNEL_PARTY, 4 }) {
		ASSERT_NE(g_chat().addUserToChannel(player, channelId), nullptr);
	}
	ASSERT_NE(g_chat().createPrivateChannel(player), nullptr);

	for (const uint16_t channelId : { CHANNEL_GUILD, CHANNEL_PARTY, 4, 100 }) {
		EXPECT_TRUE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_R1, "hi", channelId));
	}
	EXPECT_EQ(takePackets(player), Packets({ "talk 0 7 [Knight] hi", "talk 1 7 [Knight] hi", "talk 4 14 [Knight] hi", "talk 100 7 [Knight] hi" }));

	player->setGuildRank(guild->getRankByLevel(2));
	EXPECT_TRUE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_Y, "hi", CHANNEL_GUILD));
	player->setGuildRank(nullptr);
	EXPECT_TRUE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_O, "hi", CHANNEL_GUILD));
	EXPECT_EQ(takePackets(player), Packets({ "talk 0 8 [Knight] hi", "talk 0 7 [Knight] hi" }));
}

TEST_F(ChatTest, OnlyMembersTalkAndListen) {
	writeChannels(R"(<channel id="4" name="Open" public="1" />)");
	ASSERT_TRUE(g_chat().load());
	const auto member = createPlayer(1, "Member");
	const auto outsider = createPlayer(2, "Outsider");
	ASSERT_NE(g_chat().addUserToChannel(member, 4), nullptr);

	EXPECT_FALSE(g_chat().talkToChannel(outsider, TALKTYPE_CHANNEL_Y, "hi", 4));
	EXPECT_FALSE(g_chat().talkToChannel(member, TALKTYPE_CHANNEL_Y, "hi", 9));
	EXPECT_TRUE(g_chat().talkToChannel(member, TALKTYPE_CHANNEL_Y, "hello", 4));
	g_chat().getChannelById(4)->sendToAll("news", TALKTYPE_CHANNEL_O);

	EXPECT_EQ(takePackets(member), Packets({ "talk 4 7 [Member] hello", "broadcast 4 8 [] news" }));
	EXPECT_EQ(takePackets(outsider), Packets {});
}

TEST_F(ChatTest, TheListHasAFixedOrder) {
	writeChannels(R"(<channel id="5" name="Five" /><channel id="3" name="Three" />)");
	ASSERT_TRUE(g_chat().load());
	const auto player = createPremiumPlayer(1, "Knight");
	EXPECT_EQ(getListedIds(player), std::vector<uint16_t>({ 3, 5, CHANNEL_PRIVATE }));
	EXPECT_EQ(g_chat().getChannelList(player).back()->getName(), "Private Chat Channel");

	player->setGuild(createGuild(10, "Red"));
	player->setParty(std::make_shared<Party>());
	const auto friendOfKnight = createPremiumPlayer(2, "Friend");
	const auto friendChannel = g_chat().createPrivateChannel(friendOfKnight);
	ASSERT_NE(friendChannel, nullptr);
	friendChannel->invitePlayer(friendOfKnight, player);
	EXPECT_EQ(getListedIds(player), std::vector<uint16_t>({ 0, 1, 3, 5, 100, CHANNEL_PRIVATE }));

	// The offer of a private channel is only for who does not have one.
	ASSERT_NE(g_chat().createPrivateChannel(player), nullptr);
	EXPECT_EQ(getListedIds(player), std::vector<uint16_t>({ 0, 1, 3, 5, 100, 101 }));

	// The list makes nobody a member.
	EXPECT_TRUE(g_chat().getGuildChannelById(10)->getUsers().empty());

	EXPECT_EQ(getListedIds(createPlayer(3, "Free")), std::vector<uint16_t>({ 3, 5 }));
}

TEST_F(ChatTest, ReservedIdsInTheFileGiveWayToTheGuildAndTheParty) {
	writeChannels(R"(<channel id="0" name="Zero" /><channel id="1" name="One" />)");
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");
	EXPECT_EQ(getListedIds(player), std::vector<uint16_t> {});
	EXPECT_EQ(g_chat().addUserToChannel(player, 0), nullptr);
	EXPECT_EQ(g_chat().addUserToChannel(player, 1), nullptr);

	player->setParty(std::make_shared<Party>());
	EXPECT_EQ(getListedIds(player), std::vector<uint16_t>({ 1, 1 }));
	EXPECT_EQ(g_chat().getChannel(player, 1)->getName(), "Party");
}

TEST_F(ChatTest, LogoutLeavesOnlyTheChannelsOfThePlayerAndInOrder) {
	writeChannels(R"(<channel id="3" name="Three" /><channel id="4" name="Four" /><channel id="5" name="Five" />)");
	ASSERT_TRUE(g_chat().load());
	const auto watcher = createPremiumPlayer(1, "Watcher");
	const auto leaver = createPremiumPlayer(2, "Leaver");
	const auto guild = createGuild(10, "Red");
	const auto party = std::make_shared<Party>();
	for (const auto &player : { watcher, leaver }) {
		player->setGuild(guild);
		player->setParty(party);
	}

	const auto watcherChannel = g_chat().createPrivateChannel(watcher);
	const auto leaverChannel = g_chat().createPrivateChannel(leaver);
	ASSERT_NE(watcherChannel, nullptr);
	ASSERT_NE(leaverChannel, nullptr);
	watcherChannel->invitePlayer(watcher, leaver);
	leaverChannel->invitePlayer(leaver, watcher);

	for (const uint16_t channelId : { 3, 4, 5, 0, 1, 101 }) {
		ASSERT_NE(g_chat().addUserToChannel(watcher, channelId), nullptr) << channelId;
	}
	// In another order, and without the channel 4.
	for (const uint16_t channelId : { 100, 0, 1, 5, 3 }) {
		ASSERT_NE(g_chat().addUserToChannel(leaver, channelId), nullptr) << channelId;
	}
	(void)takePackets(watcher);
	(void)takePackets(leaver);

	g_chat().removeUserFromAllChannels(leaver);
	EXPECT_EQ(takePackets(watcher), Packets({ "leave 3 Leaver", "leave 5 Leaver", "leave 1 Leaver", "leave 0 Leaver", "leave 100 Leaver", "leave 101 Leaver", "close 101" }));
	EXPECT_EQ(takePackets(leaver), Packets {});

	EXPECT_FALSE(watcherChannel->isInvited(leaver->getGUID()));
	EXPECT_EQ(g_chat().getPrivateChannel(leaver), nullptr);
	EXPECT_EQ(g_chat().getChannel(watcher, 101), nullptr);
	EXPECT_TRUE(g_chat().getChannelById(4)->hasUser(watcher));

	// Nothing is left to do.
	g_chat().removeUserFromAllChannels(leaver);
	EXPECT_EQ(takePackets(watcher), Packets {});
}

TEST_F(ChatTest, LogoutReleasesThePlayer) {
	writeChannels(R"(<channel id="3" name="Three" />)");
	ASSERT_TRUE(g_chat().load());
	const auto owner = createPremiumPlayer(1, "Owner");
	auto player = createPremiumPlayer(2, "Leaver");
	const auto channel = g_chat().createPrivateChannel(owner);
	ASSERT_NE(channel, nullptr);
	channel->invitePlayer(owner, player);
	ASSERT_NE(g_chat().createPrivateChannel(player), nullptr);
	for (const uint16_t channelId : { 3, 100 }) {
		ASSERT_NE(g_chat().addUserToChannel(player, channelId), nullptr) << channelId;
	}

	g_chat().removeUserFromAllChannels(player);
	const std::weak_ptr<Player> weakPlayer = player;
	forget(player);
	player.reset();
	EXPECT_TRUE(weakPlayer.expired());
}
