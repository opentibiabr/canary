/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/management/online_names.hpp"

#include <gtest/gtest.h>

class OnlineNamesTest : public ::testing::Test {
protected:
	void expectFound(std::string_view start, std::string_view name) const {
		std::string result;
		EXPECT_EQ(RETURNVALUE_NOERROR, m_names.findByStart(start, result)) << start;
		EXPECT_EQ(name, result) << start;
	}

	void expectError(std::string_view start, ReturnValue error) const {
		std::string result = "unchanged";
		EXPECT_EQ(error, m_names.findByStart(start, result)) << start;
		EXPECT_EQ("unchanged", result) << start;
	}

	OnlineNames &names() {
		return m_names;
	}

private:
	OnlineNames m_names;
};

TEST_F(OnlineNamesTest, FindsTheOnlyNameWithTheStart) {
	names().add("eduardo");
	names().add("eric the knight");
	names().add("majesty");

	expectFound("ed", "eduardo");
	expectFound("eric t", "eric the knight");
	expectFound("m", "majesty");
	expectFound("majesty", "majesty");
}

TEST_F(OnlineNamesTest, RefusesAStartOfMoreThanOneName) {
	names().add("eduardo");
	names().add("eric");

	expectError("e", RETURNVALUE_NAMEISTOOAMBIGUOUS);
	expectError("", RETURNVALUE_NAMEISTOOAMBIGUOUS);
}

TEST_F(OnlineNamesTest, RefusesAFullNameThatIsTheStartOfAnother) {
	names().add("bob");
	names().add("bobby");

	expectError("bob", RETURNVALUE_NAMEISTOOAMBIGUOUS);
	expectFound("bobb", "bobby");
}

TEST_F(OnlineNamesTest, DoesNotFindANameThatIsNotOnline) {
	expectError("", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);

	names().add("eduardo");

	expectError("f", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
	expectError("a", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
	expectError("eduardo the great", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
}

TEST_F(OnlineNamesTest, ForgetsOnlyTheNameThatLeaves) {
	names().add("bob");
	names().add("bobby");
	names().remove("bob");
	names().remove("bo");

	expectFound("b", "bobby");

	names().remove("bobby");
	expectError("b", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
}

TEST_F(OnlineNamesTest, KeepsANameOnlyOnce) {
	names().add("bob");
	names().add("bob");
	expectFound("b", "bob");

	names().remove("bob");
	expectError("b", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
}

TEST_F(OnlineNamesTest, FindsNamesWithCharactersOutsideAscii) {
	names().add("j\xF6rg");
	names().add("jorge");

	expectFound("j\xF6", "j\xF6rg");
	expectError("j", RETURNVALUE_NAMEISTOOAMBIGUOUS);
}
