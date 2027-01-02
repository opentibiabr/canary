/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/grouping/groups.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>

	#include <pugixml.hpp>
#endif

#include "injection_fixture.hpp"

class GroupsTest : public testing::Test {
protected:
	void load(const char* text) {
		pugi::xml_document document;
		ASSERT_TRUE(document.load_string(text));
		m_groups.load(document.first_child());
	}

	[[nodiscard]] bool hasFlag(uint16_t groupId, PlayerFlags_t flag) const {
		return m_groups.getGroup(groupId)->flags[Groups::getFlagNumber(flag)];
	}

	[[nodiscard]] auto countFlags(uint16_t groupId) const {
		return std::ranges::count(m_groups.getGroup(groupId)->flags, true);
	}

private:
	InjectionFixture m_injection;

protected:
	Groups m_groups;
};

TEST_F(GroupsTest, ReadsWhatTheFileSays) {
	load(R"(<groups>
		<group id="1" name="player" access="0" maxdepotitems="0" maxvipentries="0" />
		<group id="6" name="god" access="1" maxdepotitems="5000" maxvipentries="200" />
	</groups>)");

	const auto god = m_groups.getGroup(6);
	ASSERT_NE(nullptr, god);
	EXPECT_EQ(6, god->id);
	EXPECT_EQ("god", god->name);
	EXPECT_TRUE(god->access);
	EXPECT_EQ(5000, god->maxDepotItems);
	EXPECT_EQ(200, god->maxVipEntries);
	EXPECT_FALSE(m_groups.getGroup(1)->access);
	EXPECT_EQ(nullptr, m_groups.getGroup(2));
}

TEST_F(GroupsTest, AFlagIsReadByNameInAnyCase) {
	load(R"(<groups><group id="1" maxdepotitems="0" maxvipentries="0"><flags>
		<flag ignoredbynpcs="1" />
		<flag CanBroadcast="true" />
		<flag cannotbemuted="0" />
	</flags></group></groups>)");

	EXPECT_TRUE(hasFlag(1, PlayerFlags_t::IgnoredByNpcs));
	EXPECT_TRUE(hasFlag(1, PlayerFlags_t::CanBroadcast));
	EXPECT_EQ(2, countFlags(1));
}

TEST_F(GroupsTest, AFlagThatDoesNotExistIsIgnored) {
	load(R"(<groups><group id="1" maxdepotitems="0" maxvipentries="0"><flags>
		<flag flaglast="1" />
		<flag canfly="1" />
		<flag />
	</flags></group></groups>)");

	EXPECT_EQ(0, countFlags(1));
}

TEST_F(GroupsTest, TheNumberHasTheFirstEightFlags) {
	load(R"(<groups><group id="1" maxdepotitems="0" maxvipentries="0" flags="385"><flags><flag canbroadcast="1" /></flags></group></groups>)");

	EXPECT_TRUE(hasFlag(1, PlayerFlags_t::CannotUseCombat));
	EXPECT_TRUE(hasFlag(1, PlayerFlags_t::CanSenseInvisibility));
	EXPECT_TRUE(hasFlag(1, PlayerFlags_t::CanBroadcast));
	EXPECT_EQ(3, countFlags(1));
}

TEST_F(GroupsTest, AnotherLoadReplacesTheGroups) {
	load(R"(<groups><group id="1" name="old" maxdepotitems="0" maxvipentries="0" /><group id="2" maxdepotitems="0" maxvipentries="0" /></groups>)");
	const auto old = m_groups.getGroup(1);
	load(R"(<groups><group id="1" name="new" maxdepotitems="0" maxvipentries="0" /></groups>)");

	EXPECT_EQ("new", m_groups.getGroup(1)->name);
	EXPECT_EQ(nullptr, m_groups.getGroup(2));
	EXPECT_EQ("old", old->name);
}

TEST_F(GroupsTest, EachFlagHasItsNumber) {
	for (uint8_t number = 0; number < Groups::getFlagNumber(PlayerFlags_t::FlagLast); ++number) {
		EXPECT_EQ(number, Groups::getFlagNumber(Groups::getFlagFromNumber(number)));
	}
}
