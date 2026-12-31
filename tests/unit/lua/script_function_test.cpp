/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "lua/scripts/script_function.hpp"

namespace {
	std::string describeCaller() {
		return "[Owner] ";
	}
}

class ScriptFunctionTest : public ScriptEventsTest {
protected:
	[[nodiscard]] ScriptFunction bind(const std::string &body) const {
		ScriptFunction function;
		pushFunction(body);
		EXPECT_TRUE(function.bindFromStack("Owner"));
		return function;
	}

	/// Takes all the environments, so the next call finds none.
	class NoFreeEnvironment {
	public:
		NoFreeEnvironment() {
			while (Lua::reserveScriptEnv()) {
				++m_taken;
			}
		}
		~NoFreeEnvironment() {
			for (int i = 0; i < m_taken; ++i) {
				Lua::resetScriptEnv();
			}
		}
		NoFreeEnvironment(const NoFreeEnvironment &) = delete;
		NoFreeEnvironment &operator=(const NoFreeEnvironment &) = delete;

	private:
		int m_taken = 0;
	};
};

TEST_F(ScriptFunctionTest, OnlyFalseNilAndNothingAnswerNo) {
	for (const std::string body : { "", "return", "return nil", "return false", "return false, true" }) {
		EXPECT_FALSE(bind(body).callForAnswer(describeCaller)) << body;
	}
	for (const std::string body : { "return true", "return 0", "return ''", "return {}", "return true, false" }) {
		EXPECT_TRUE(bind(body).callForAnswer(describeCaller)) << body;
	}
	EXPECT_EQ(0U, getLogger().logCount());
}

TEST_F(ScriptFunctionTest, AnErrorOfTheScriptIsReportedAndAnswersNo) {
	const auto function = bind("error('broken')");
	EXPECT_FALSE(function.callForAnswer(describeCaller, 1, 2));
	function.call(describeCaller, 1);
	bool wasRead = false;
	function.callForResults<2>(
		describeCaller, [&wasRead](lua_State*) { wasRead = true; }, 1
	);

	EXPECT_FALSE(wasRead);
	EXPECT_EQ(3U, countLogs("error", "broken"));
	EXPECT_EQ(3U, getLogger().logCount());
}

TEST_F(ScriptFunctionTest, TheReaderFindsAlwaysTheNumberOfResultsThatItAskedFor) {
	std::string found;
	const auto read = [&found](lua_State* L) {
		found.clear();
		for (int i = -3; i < 0; ++i) {
			if (lua_isboolean(L, i)) {
				found += Lua::getBoolean(L, i) ? "true " : "false ";
			} else {
				found += lua_isnil(L, i) ? "nil " : Lua::getString(L, i) + " ";
			}
		}
	};
	bind("return 1").callForResults<3>(describeCaller, read);
	EXPECT_EQ("1 nil nil ", found);
	bind("return 1, 2, 3, 4").callForResults<3>(describeCaller, read);
	EXPECT_EQ("1 2 3 ", found);
	bind("return ...").callForResults<3>(describeCaller, read, uint8_t { 255 }, true, std::string("text"));
	EXPECT_EQ("255 true text ", found);
}

TEST_F(ScriptFunctionTest, EachArgumentHasItsTypeInLua) {
	const auto function = bind("write(...)");
	CombatDamage damage;
	damage.primary = { COMBAT_FIREDAMAGE, -10 };
	damage.secondary = { COMBAT_HEALING, 5 };
	damage.origin = ORIGIN_SPELL;
	function.call(describeCaller, createMonster("Rat"), std::shared_ptr<Creature>(createPlayer("Hero")), createPlayer("Hero"), std::shared_ptr<Creature>(), std::shared_ptr<Item>(), damage, uint8_t { 200 }, SKILL_LEVEL, false);

	const auto texts = takeTexts();
	ASSERT_EQ(1U, texts.size());
	EXPECT_EQ(fmt::format("Monster:{} Player:Hero Player:Hero nil {{0000}} -10 {} 5 7 {} 200 14 false", createMonster("Rat")->getName(), static_cast<int>(COMBAT_FIREDAMAGE), static_cast<int>(ORIGIN_SPELL)), texts[0]);
}

TEST_F(ScriptFunctionTest, AFailedBindingForgetsTheFunctionOfBefore) {
	auto function = bind("return true");
	EXPECT_TRUE(function.isBound());

	run("return 'nothing stays in the stack'");
	EXPECT_FALSE(function.bindFromStack("Owner"));
	EXPECT_FALSE(function.isBound());
	EXPECT_EQ(1U, countLogs("error", "[Owner::bindFunction] Failed to load event."));

	EXPECT_FALSE(function.callForAnswer(describeCaller));
	EXPECT_EQ(1U, countLogs("error", "attempt to call a nil value"));
}

TEST_F(ScriptFunctionTest, TheTextOfTheLimitIsBuiltOnlyWhenThereIsNoEnvironment) {
	const auto function = bind("return true");
	int descriptions = 0;
	const auto countingDescribe = [&descriptions] {
		++descriptions;
		return std::string("[Owner] ");
	};
	EXPECT_TRUE(function.callForAnswer(countingDescribe));
	EXPECT_EQ(0, descriptions);

	{
		const NoFreeEnvironment noFreeEnvironment;
		EXPECT_FALSE(function.callForAnswer(countingDescribe));
		function.call(countingDescribe);
		function.callForResults<1>(countingDescribe, [](lua_State*) { ADD_FAILURE() << "there is no result to read"; });
	}
	EXPECT_EQ(3, descriptions);
	EXPECT_EQ(3U, countLogs("error", "[Owner] Call stack overflow. Too many lua script calls being nested."));
	EXPECT_TRUE(function.callForAnswer(countingDescribe));
}

TEST_F(ScriptFunctionTest, AScriptCanCallAnotherOne) {
	const auto inner = bind("write('inner') return false");
	setAction([&inner] { EXPECT_FALSE(inner.callForAnswer(describeCaller)); });
	EXPECT_TRUE(bind("act() write('outer') return true").callForAnswer(describeCaller));
	EXPECT_EQ((std::vector<std::string> { "inner", "outer" }), takeTexts());
}
