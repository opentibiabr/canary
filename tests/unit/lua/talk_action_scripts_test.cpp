/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "account/account.hpp"
#include "enums/account_group_type.hpp"
#include "enums/account_type.hpp"
#include "lua/creature/talkaction.hpp"
#include "lua/functions/events/talk_action_functions.hpp"

// Says texts whose talkactions are real functions of scripts.
class TalkActionScriptsTest : public ScriptEventsTest {
protected:
	void SetUp() override {
		ScriptEventsTest::SetUp();
		TalkActionFunctions::init(g_luaEnvironment().getLuaState());
		g_talkActions().clear();
		m_player = createPlayer("Hero");
	}

	void TearDown() override {
		setAction(nullptr);
		g_talkActions().clear();
		m_player.reset();
		ScriptEventsTest::TearDown();
	}

	/// Creates a talkaction, which stays in the global "talk", and returns what register() answers.
	std::string add(const std::string &words, const std::string &body, const std::string &options = "talk:separator(' ')") const {
		return run(fmt::format("talk = TalkAction({}) talk:groupType('normal') {} talk:onSay(function(player, words, param, type) {} end) return tostring(talk:register())", words, options, body));
	}
	/// Adds one that writes its words and what it receives as the parameter.
	void addEcho(const std::string &words, bool answer = true, const std::string &options = "talk:separator(' ')") const {
		EXPECT_EQ("true", add(words, fmt::format("write([[{}]], '<' .. param .. '>') return {}", words, answer), options));
	}

	/// True when a talkaction took the text.
	bool say(const std::string &message, SpeakClasses type = TALKTYPE_SAY) const {
		return g_talkActions().checkPlayerCanSayTalkAction(m_player, type, message) == TALKACTION_BREAK;
	}
	/// Says the text and returns what the scripts wrote.
	std::vector<std::string> hear(const std::string &message) const {
		(void)say(message);
		return takeTexts();
	}

	void setAccountType(uint8_t type) const {
		if (!m_player->getAccount()) {
			// There is no such account to load, and only its type matters here.
			(void)m_player->setAccount(1);
		}
		(void)m_player->getAccount()->setAccountType(static_cast<AccountType>(type));
	}

	using Texts = std::vector<std::string>;

private:
	std::shared_ptr<Player> m_player;
};

// The call

TEST_F(TalkActionScriptsTest, TheFunctionReceivesThePlayerTheTextTheParameterAndTheType) {
	ASSERT_EQ("true", add("'/x'", "write(player, '<' .. words .. '>', '<' .. param .. '>', type) return true"));
	EXPECT_TRUE(say("/x  a b ", TALKTYPE_YELL));
	EXPECT_EQ((Texts { fmt::format("Player:Hero </x  a b > <a b > {}", static_cast<int>(TALKTYPE_YELL)) }), takeTexts());
}

TEST_F(TalkActionScriptsTest, AnyAnswerExceptFalseAndNilTakesTheText) {
	for (const auto &[answer, isTaken] : { std::pair { "true", true }, { "0", true }, { "''", true }, { "false", false }, { "nil", false }, { "", false } }) {
		g_talkActions().clear();
		ASSERT_EQ("true", add("'/x'", fmt::format("return {}", answer)));
		EXPECT_EQ(isTaken, say("/x")) << answer;
	}
}

TEST_F(TalkActionScriptsTest, AnErrorOfTheScriptDoesNotTakeTheText) {
	ASSERT_EQ("true", add("'/x'", "error('wrong')"));
	EXPECT_FALSE(say("/x"));
	EXPECT_EQ(1U, countLogs("error", "Lua Script Error"));
}

TEST_F(TalkActionScriptsTest, TooManyNestedCallsAreReported) {
	ASSERT_EQ("true", add("'/x', '/y'", "return true"));
	int reserved = 0;
	while (Lua::reserveScriptEnv()) {
		++reserved;
	}
	const bool isTaken = say("/x");
	while (reserved-- > 0) {
		Lua::resetScriptEnv();
	}
	EXPECT_FALSE(isTaken);
	EXPECT_EQ(1U, countLogs("error", "[TalkAction::executeSay - Player Hero words /x, /y] Call stack overflow. Too many lua script calls being nested."));
}

// The words

TEST_F(TalkActionScriptsTest, OnlyTheWholeFirstWordCounts) {
	addEcho("'/x'");
	for (const auto* message : { "", "/", "/xy", "/X", "/x\"", "/x,a", " /x", "hello /x", "hello" }) {
		EXPECT_EQ(Texts {}, hear(message)) << message;
	}
	for (const auto* message : { "/x", "/x a", "/x\ta", "/x\na", "/x\va", "/x\fa", "/x\ra" }) {
		EXPECT_EQ(1U, hear(message).size()) << message;
	}
}

TEST_F(TalkActionScriptsTest, EachWordOfATalkactionRunsIt) {
	addEcho("'/pos', '!pos'");
	EXPECT_EQ((Texts { "'/pos', '!pos' <1>" }), hear("/pos 1"));
	EXPECT_EQ((Texts { "'/pos', '!pos' <2>" }), hear("!pos 2"));
	EXPECT_EQ(Texts {}, hear("/pos, !pos"));
	EXPECT_EQ("/pos, !pos", run("return talk:getName()"));
}

TEST_F(TalkActionScriptsTest, ACommaInsideAWordSeparatesTwoWords) {
	addEcho("'!a,b'");
	EXPECT_EQ(1U, hear("!a").size());
	EXPECT_EQ(1U, hear("b").size());
	EXPECT_EQ(Texts {}, hear("!a,b"));
}

TEST_F(TalkActionScriptsTest, SpacesAroundAWordAreIgnoredOnlyInAList) {
	addEcho("'/alone '");
	addEcho("'/first ', ' /second'");
	addEcho("'/two words'");
	EXPECT_EQ(Texts {}, hear("/alone"));
	EXPECT_EQ(1U, hear("/first").size());
	EXPECT_EQ(1U, hear("/second").size());
	EXPECT_EQ(Texts {}, hear("/two words"));
}

TEST_F(TalkActionScriptsTest, AWordCanHaveLettersOutsideOfAscii) {
	addEcho("'!pre\xE7o'");
	EXPECT_EQ(1U, hear("!pre\xE7o 1").size());
	EXPECT_EQ(Texts {}, hear("!pre\xE7"));
}

// The parameter

TEST_F(TalkActionScriptsTest, OnlyTheSpacesBeforeTheParameterAreCut) {
	ASSERT_EQ("true", add("'/x'", "write('<' .. param .. '>') return true"));
	EXPECT_EQ((Texts { "<>" }), hear("/x"));
	EXPECT_EQ((Texts { "<>" }), hear("/x   "));
	EXPECT_EQ((Texts { "<a  b  >" }), hear("/x   a  b  "));
	EXPECT_EQ((Texts { "<\ta>" }), hear("/x \ta"));
	EXPECT_EQ((Texts { "</x \"a\">" }), hear("/x /x \"a\""));
}

TEST_F(TalkActionScriptsTest, WithoutASpaceAsSeparatorThereIsNoParameter) {
	ASSERT_EQ("true", add("'/x'", "write('<' .. param .. '>') return true", ""));
	EXPECT_EQ((Texts { "<>" }), hear("/x  "));
	EXPECT_EQ((Texts { "<>" }), hear("/x \""));
	for (const auto* message : { "/x a", "/x \"a", "/x \" ", "/x\t" }) {
		EXPECT_EQ(Texts {}, hear(message)) << message;
	}

	run("talk:separator('ab')");
	EXPECT_EQ((Texts { "<b>" }), hear("/x ab"));
	EXPECT_EQ(Texts {}, hear("/x abc"));
	run("talk:separator('')");
	EXPECT_EQ((Texts { "<>" }), hear("/x"));
	EXPECT_EQ(Texts {}, hear("/x a"));
}

// More than one talkaction for a word

TEST_F(TalkActionScriptsTest, TheyRunByTheOrderOfTheirNamesUntilOneTakesTheText) {
	addEcho("'/x', '/c'", true);
	addEcho("'/x', '/b'", false);
	addEcho("'/x', '/d'", true);
	addEcho("'/x'", false);
	EXPECT_EQ((Texts { "'/x' <1>", "'/x', '/b' <1>", "'/x', '/c' <1>" }), hear("/x 1"));
}

TEST_F(TalkActionScriptsTest, ARefusedTextGoesToTheNextOne) {
	addEcho("'/x'", true, "");
	addEcho("'/x', '/y'");
	addEcho("'/z', '/x'");
	EXPECT_EQ((Texts { "'/x' <>" }), hear("/x"));
	EXPECT_EQ((Texts { "'/x', '/y' <1>" }), hear("/x 1"));
}

TEST_F(TalkActionScriptsTest, AWordTwiceInOneTalkactionRunsItTwice) {
	addEcho("'/x', '/x'", false);
	EXPECT_EQ(2U, hear("/x").size());
}

// The permission

TEST_F(TalkActionScriptsTest, TheAccountDecidesWhichOnesThePlayerCanUse) {
	const std::vector<std::string> groups { "normal", "tutor", "senior tutor", "gamemaster", "community manager", "god" };
	for (uint8_t account = ACCOUNT_TYPE_NORMAL; account <= ACCOUNT_TYPE_GOD; ++account) {
		setAccountType(account);
		for (uint8_t group = GROUP_TYPE_NORMAL; group <= GROUP_TYPE_GOD; ++group) {
			g_talkActions().clear();
			addEcho("'/x'", true, fmt::format("talk:separator(' ') talk:groupType('{}')", groups[group - 1]));
			EXPECT_EQ(account >= group, say("/x")) << "account " << int { account } << ", group " << int { group };
		}
	}
	EXPECT_EQ(0U, countLogs("warning", "invalid account type"));
}

TEST_F(TalkActionScriptsTest, AnAccountOfAnUnknownTypeUsesOnlyWhatHasNoGroup) {
	addEcho("'/x'");
	for (const uint8_t account : { 0, 7 }) {
		run("talk:groupType(1)");
		setAccountType(account);
		EXPECT_FALSE(say("/x"));
		run("talk:groupType(0)");
		EXPECT_TRUE(say("/x"));
		EXPECT_EQ(2U, countLogs("warning", fmt::format("[TalkActions::checkWord] Error invalid account type: {}", account)));
	}
	EXPECT_FALSE(say("hello"));
	EXPECT_EQ(4U, countLogs("warning", "invalid account type"));
}

// The registration

TEST_F(TalkActionScriptsTest, ATalkactionNeedsAFunctionAGroupAndANewName) {
	EXPECT_EQ("false", run("return tostring(TalkAction('/x'):register())"));
	EXPECT_EQ("false", run("local talk = TalkAction('/x') talk:groupType('normal') return tostring(talk:onSay('text')) and tostring(talk:register())"));
	EXPECT_EQ(1U, countLogs("error", "[TalkAction::bindFunction] Failed to load event."));
	// A refused script reports its error in the environment that the server reserves to load it.
	ASSERT_TRUE(Lua::reserveScriptEnv());
	EXPECT_EQ("false", add("'/x'", "return true", "talk:groupType(0)"));
	Lua::resetScriptEnv();
	EXPECT_FALSE(say("/x"));

	addEcho("'/x'");
	EXPECT_EQ("false", add("'/x'", "write('second') return true"));
	EXPECT_EQ((Texts { "'/x' <>" }), hear("/x"));
	EXPECT_EQ(1U, g_talkActions().getTalkActionsMap().size());
}

TEST_F(TalkActionScriptsTest, AChangeAfterTheRegistrationCountsAtOnce) {
	addEcho("'/x'");
	run("talk:onSay(function() write('new') return true end)");
	EXPECT_EQ((Texts { "new" }), hear("/x a"));
	run("talk:groupType('god')");
	EXPECT_FALSE(say("/x a"));
	run("talk:groupType('normal') talk:onSay('text')");
	EXPECT_FALSE(say("/x a"));
	EXPECT_EQ(1U, countLogs("error", "attempt to call a nil value"));
}

// Changes while a script runs

TEST_F(TalkActionScriptsTest, AScriptCanLoadAllOfThemAgain) {
	for (const bool answer : { true, false }) {
		g_talkActions().clear();
		addEcho("'/x', '/other'");
		ASSERT_EQ("true", add("'/x'", fmt::format("write('first') act() return {}", answer)));
		run("talk = nil collectgarbage()");
		setAction([this] {
			g_talkActions().clear();
			addEcho("'/new'");
			(void)run("talk = nil collectgarbage()");
		});

		// The ones that were there when the player spoke still answer to this text.
		EXPECT_TRUE(say("/x 1"));
		EXPECT_EQ(answer ? Texts { "first" } : (Texts { "first", "'/x', '/other' <1>" }), takeTexts());

		EXPECT_FALSE(say("/x 1"));
		EXPECT_TRUE(say("/new"));
		(void)takeTexts();
	}
}

TEST_F(TalkActionScriptsTest, ANewOneForTheSameWordAnswersToTheNextText) {
	ASSERT_EQ("true", add("'/x'", "write('first') act() return false"));
	setAction([this, isAdded = false]() mutable {
		if (!std::exchange(isAdded, true)) {
			addEcho("'/x', '/late'");
		}
	});
	EXPECT_EQ((Texts { "first" }), hear("/x"));
	EXPECT_EQ((Texts { "first", "'/x', '/late' <>" }), hear("/x"));
}
