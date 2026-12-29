/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "chat_test_fixture.hpp"

namespace {
	// Writes each call in the global "calls", with the player as a member or not. The global "refused" stops the players.
	constexpr auto recordingScript = R"(
		calls = ""
		local function note(name, player)
			calls = (calls or "") .. name .. (isMember(player, 4) and "+" or "-") .. " "
		end
		function canJoin(player) note("canJoin", player) return not refused end
		function onJoin(player) note("onJoin", player) return not refusedInside end
		function onLeave(player) note("onLeave", player) end
		function onSpeak(player, type, message) note("onSpeak" .. type .. message, player) return true end
	)";
	constexpr auto scriptedChannel = R"(<channel id="4" name="Scripted" script="test.lua" />)";
}

TEST_F(ChatTest, AChannelWithoutCallbacksAcceptsEverything) {
	writeScript("test.lua", "");
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");

	ASSERT_NE(g_chat().addUserToChannel(player, 4), nullptr);
	EXPECT_TRUE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_O, "hi", 4));
	EXPECT_TRUE(g_chat().removeUserFromChannel(player, 4));
	EXPECT_EQ(takePackets(player), Packets({ "talk 4 8 [Knight] hi" }));
}

TEST_F(ChatTest, TheCallbacksRunAtTheirMoment) {
	writeScript("test.lua", recordingScript);
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");

	ASSERT_NE(g_chat().addUserToChannel(player, 4), nullptr);
	EXPECT_EQ(takeLuaText("calls"), "canJoin- onJoin- ");
	EXPECT_TRUE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_Y, "hi", 4));
	EXPECT_EQ(takeLuaText("calls"), "canJoin+ onSpeak7hi+ ");
	EXPECT_TRUE(g_chat().removeUserFromChannel(player, 4));
	EXPECT_EQ(takeLuaText("calls"), "canJoin+ onLeave- ");

	// The script hears also who is not a member.
	EXPECT_FALSE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_Y, "hi", 4));
	EXPECT_EQ(takeLuaText("calls"), "canJoin- onSpeak7hi- ");
}

TEST_F(ChatTest, ARefusedPlayerCanStillLeave) {
	writeScript("test.lua", recordingScript);
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");
	ASSERT_NE(g_chat().addUserToChannel(player, 4), nullptr);

	runLua("refused = true calls = ''");
	EXPECT_EQ(g_chat().getChannel(player, 4), nullptr);
	EXPECT_EQ(getListedIds(player), std::vector<uint16_t> {});
	EXPECT_FALSE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_Y, "hi", 4));
	EXPECT_EQ(takeLuaText("calls"), "canJoin+ canJoin+ canJoin+ ");

	EXPECT_TRUE(g_chat().removeUserFromChannel(player, 4));
	EXPECT_EQ(takeLuaText("calls"), "canJoin+ onLeave- ");
	EXPECT_EQ(g_chat().addUserToChannel(player, 4), nullptr);
}

TEST_F(ChatTest, OnJoinCanRefuse) {
	writeScript("test.lua", recordingScript);
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto member = createPlayer(1, "Member");
	const auto refused = createPlayer(2, "Refused");
	ASSERT_NE(g_chat().addUserToChannel(member, 4), nullptr);

	runLua("refusedInside = true");
	EXPECT_EQ(g_chat().addUserToChannel(refused, 4), nullptr);
	EXPECT_FALSE(g_chat().getChannelById(4)->hasUser(refused));
	EXPECT_EQ(takePackets(member), Packets {});
}

TEST_F(ChatTest, TheAnswerOfCanJoinFollowsTheTruthOfLua) {
	writeScript("test.lua", "function canJoin(player) return answer end");
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");

	for (const auto* accepted : { "true", "0", "''" }) {
		runLua(fmt::format("answer = {}", accepted));
		EXPECT_NE(g_chat().getChannel(player, 4), nullptr) << accepted;
	}
	for (const auto* refused : { "false", "nil" }) {
		runLua(fmt::format("answer = {}", refused));
		EXPECT_EQ(g_chat().getChannel(player, 4), nullptr) << refused;
	}
}

TEST_F(ChatTest, OnSpeakCanBlockOrChangeTheClass) {
	writeScript("test.lua", "function onSpeak(player, type, message) return answer end");
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");
	ASSERT_NE(g_chat().addUserToChannel(player, 4), nullptr);

	const std::vector<std::pair<std::string, Packets>> cases {
		{ "true", { "talk 4 7 [Knight] hi" } },
		{ "8", { "talk 4 8 [Knight] hi" } },
		{ "'14'", { "talk 4 14 [Knight] hi" } },
		// Only 8 bits stay.
		{ "264", { "talk 4 8 [Knight] hi" } },
		// The anonymous class does not show who speaks.
		{ "255", { "talk 4 14 [] hi" } },
		{ "false", {} },
		{ "nil", {} },
		{ "'text'", {} },
		{ "{}", {} },
	};
	for (const auto &[answer, packets] : cases) {
		runLua(fmt::format("answer = {}", answer));
		EXPECT_EQ(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_Y, "hi", 4), !packets.empty()) << answer;
		EXPECT_EQ(takePackets(player), packets) << answer;
	}
}

TEST_F(ChatTest, ACallbackThatFailsRefuses) {
	writeScript("test.lua", R"(
		function canJoin(player) if failing == "canJoin" then error("broken") end return true end
		function onJoin(player) if failing == "onJoin" then error("broken") end return true end
		function onLeave(player) error("broken") end
		function onSpeak(player, type, message) error("broken") end
	)");
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");
	const auto freeIndex = Lua::scriptEnvIndex;

	runLua("failing = 'canJoin'");
	EXPECT_EQ(g_chat().addUserToChannel(player, 4), nullptr);
	runLua("failing = 'onJoin'");
	EXPECT_EQ(g_chat().addUserToChannel(player, 4), nullptr);
	runLua("failing = nil");
	ASSERT_NE(g_chat().addUserToChannel(player, 4), nullptr);
	EXPECT_FALSE(g_chat().talkToChannel(player, TALKTYPE_CHANNEL_Y, "hi", 4));
	EXPECT_EQ(takePackets(player), Packets {});

	// The player already left when the callback runs.
	EXPECT_TRUE(g_chat().removeUserFromChannel(player, 4));
	EXPECT_FALSE(g_chat().getChannelById(4)->hasUser(player));
	EXPECT_EQ(Lua::scriptEnvIndex, freeIndex);
}

TEST_F(ChatTest, TooManyNestedScriptsRefuse) {
	writeScript("test.lua", R"(
		function canJoin(player) return true end
		function onJoin(player) return true end
		function onLeave(player) end
		function onSpeak(player, type, message) return true end
	)");
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");
	const auto channel = g_chat().getChannelById(4);
	ASSERT_NE(channel, nullptr);
	ASSERT_TRUE(channel->addUser(player));

	const auto withoutFreeSlot = [](const auto &call) {
		const auto previousIndex = std::exchange(Lua::scriptEnvIndex, 15);
		const bool result = call();
		Lua::scriptEnvIndex = previousIndex;
		return result;
	};

	EXPECT_FALSE(withoutFreeSlot([&channel, &player] { return channel->admits(player); }));
	EXPECT_FALSE(withoutFreeSlot([&channel, &player] { return channel->talk(player, TALKTYPE_CHANNEL_Y, "hi"); }));
	EXPECT_TRUE(withoutFreeSlot([&channel, &player] { return channel->removeUser(player); }));
	EXPECT_FALSE(withoutFreeSlot([&channel, &player] { return channel->addUser(player); }));

	EXPECT_TRUE(hasLog("error", "[CanJoinChannelEvent::execute - Player Knight, on channel Scripted] Call stack overflow. Too many lua script calls being nested."));
	EXPECT_TRUE(hasLog("error", "[OnSpeakChannelEvent::execute - Player Knight, type 7] Call stack overflow. Too many lua script calls being nested."));
	EXPECT_TRUE(hasLog("error", "[OnLeaveChannelEvent::execute - Player Knight, on channel Scripted] Call stack overflow. Too many lua script calls being nested."));
	EXPECT_TRUE(hasLog("error", "[OnJoinChannelEvent::execute - Player Knight, on channel Scripted] Call stack overflow. Too many lua script calls being nested"));
}

TEST_F(ChatTest, ReloadMakesTheMembersEnterAgain) {
	writeScript("test.lua", recordingScript);
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	const auto first = createPlayer(1, "First");
	const auto second = createPlayer(2, "Second");
	const auto third = createPlayer(3, "Third");
	for (const auto &player : { first, second, third }) {
		ASSERT_NE(g_chat().addUserToChannel(player, 4), nullptr);
	}
	const auto channel = g_chat().getChannelById(4);
	for (const auto &player : { first, second, third }) {
		(void)takePackets(player);
	}

	// The new script refuses the second player when it enters again, and nobody is told.
	writeScript("test.lua", "local entered = 0 function onJoin(player) entered = entered + 1 return entered ~= 2 end");
	writeChannels(R"(<channel id="4" name="Renamed" script="test.lua" />)");
	ASSERT_TRUE(g_chat().load());

	EXPECT_EQ(g_chat().getChannelById(4), channel);
	EXPECT_EQ(channel->getName(), "Renamed");
	EXPECT_TRUE(channel->hasUser(first));
	EXPECT_FALSE(channel->hasUser(second));
	EXPECT_TRUE(channel->hasUser(third));
	EXPECT_EQ(takePackets(first), Packets({ "join 4 Third" }));
	EXPECT_EQ(takePackets(second), Packets {});
	EXPECT_EQ(takePackets(third), Packets {});

	// The logout of the refused player has nothing to leave.
	g_chat().removeUserFromAllChannels(second);
	EXPECT_EQ(takePackets(first), Packets {});
}

TEST_F(ChatTest, ReloadChangesTheVisibility) {
	const auto first = createPlayer(1, "First");
	const auto second = createPlayer(2, "Second");
	writeChannels(R"(<channel id="4" name="Four" public="1" />)");
	ASSERT_TRUE(g_chat().load());
	ASSERT_NE(g_chat().addUserToChannel(first, 4), nullptr);
	ASSERT_NE(g_chat().addUserToChannel(second, 4), nullptr);
	EXPECT_EQ(takePackets(first), Packets {});

	writeChannels(R"(<channel id="4" name="Four" />)");
	ASSERT_TRUE(g_chat().load());
	EXPECT_FALSE(g_chat().getChannelById(4)->isPublicChannel());
	EXPECT_EQ(takePackets(first), Packets({ "join 4 Second" }));

	writeChannels(R"(<channel id="4" name="Four" public="1" />)");
	ASSERT_TRUE(g_chat().load());
	EXPECT_TRUE(g_chat().getChannelById(4)->isPublicChannel());
	EXPECT_EQ(takePackets(first), Packets {});
}

TEST_F(ChatTest, ReloadKeepsWhatTheFileDoesNotReplace) {
	writeScript("test.lua", "function canJoin(player) return false end");
	writeChannels(std::string(scriptedChannel) + R"(<channel id="5" name="Removed" />)");
	ASSERT_TRUE(g_chat().load());
	const auto player = createPlayer(1, "Knight");
	ASSERT_NE(g_chat().addUserToChannel(player, 5), nullptr);

	// Without the attribute the callbacks stay, and a channel that is not in the file stays with its members.
	writeChannels(R"(<channel id="4" name="Scripted" />)");
	ASSERT_TRUE(g_chat().load());
	EXPECT_EQ(g_chat().getChannel(player, 4), nullptr);
	ASSERT_NE(g_chat().getChannelById(5), nullptr);
	EXPECT_TRUE(g_chat().getChannelById(5)->hasUser(player));

	// A script that does not load keeps the callbacks too.
	writeScript("test.lua", "this is not Lua");
	writeChannels(scriptedChannel);
	ASSERT_TRUE(g_chat().load());
	EXPECT_EQ(g_chat().getChannel(player, 4), nullptr);
	EXPECT_TRUE(hasLog("warning", "[Chat::load] - Can not load script: test.lua"));

	// A callback that the new script does not have is gone.
	writeScript("test.lua", "function onJoin(player) return true end");
	ASSERT_TRUE(g_chat().load());
	EXPECT_NE(g_chat().getChannel(player, 4), nullptr);
}

TEST_F(ChatTest, ABrokenFileChangesNothing) {
	EXPECT_FALSE(g_chat().load());

	writeChannels(R"(<channel id="4" name="Four" public="yes" /><channel name="NoId" />)");
	ASSERT_TRUE(g_chat().load());
	ASSERT_NE(g_chat().getChannelById(4), nullptr);
	EXPECT_TRUE(g_chat().getChannelById(4)->isPublicChannel());
	ASSERT_NE(g_chat().getChannelById(0), nullptr);
	EXPECT_EQ(g_chat().getChannelById(0)->getName(), "NoId");

	writeChannels("<channel id=");
	EXPECT_FALSE(g_chat().load());
	EXPECT_EQ(g_chat().getChannelById(4)->getName(), "Four");
}

TEST_F(ChatTest, ANewChannelWithoutItsScriptStillExists) {
	writeChannels(R"(<channel id="4" name="Four" script="missing.lua" />)");
	ASSERT_TRUE(g_chat().load());
	EXPECT_TRUE(hasLog("warning", "[Chat::load] Can not load script: missing.lua"));
	EXPECT_NE(g_chat().addUserToChannel(createPlayer(1, "Knight"), 4), nullptr);
}

TEST_F(ChatTest, ACallbackCanChangeTheChat) {
	writeScript("test.lua", R"(
		function onLeave(player) closeChannel(player, 5) openChannel(player, 6) reloadChannels() end
	)");
	writeChannels(std::string(scriptedChannel) + R"(<channel id="5" name="Five" /><channel id="6" name="Six" />)");
	ASSERT_TRUE(g_chat().load());
	const auto watcher = createPlayer(1, "Watcher");
	const auto player = createPlayer(2, "Knight");
	for (const uint16_t channelId : { 4, 5, 6 }) {
		ASSERT_NE(g_chat().addUserToChannel(watcher, channelId), nullptr);
	}
	for (const uint16_t channelId : { 4, 5 }) {
		ASSERT_NE(g_chat().addUserToChannel(player, channelId), nullptr);
	}
	(void)takePackets(watcher);

	// The logout also leaves the channel that the callback opened after the current one.
	g_chat().removeUserFromAllChannels(player);
	EXPECT_EQ(takePackets(watcher), Packets({ "leave 4 Knight", "leave 5 Knight", "join 6 Knight", "join 6 Knight", "leave 6 Knight" }));
	for (const uint16_t channelId : { 4, 5, 6 }) {
		EXPECT_FALSE(g_chat().getChannelById(channelId)->hasUser(player)) << channelId;
		EXPECT_TRUE(g_chat().getChannelById(channelId)->hasUser(watcher)) << channelId;
	}
}
