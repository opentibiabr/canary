/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/storages/storages.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <map>
	#include <string>

	#include <pugixml.hpp>
#endif

#include "injection_fixture.hpp"

class StoragesTest : public testing::Test {
protected:
	using Names = std::map<std::string, uint32_t>;

	const Names &load(const char* text) {
		pugi::xml_document document;
		EXPECT_TRUE(document.load_string(text));
		m_storages.load(document.first_child());
		return m_storages.getStorageMap();
	}

private:
	InjectionFixture m_injection;
	Storages m_storages;
};

TEST_F(StoragesTest, TheKeyIsCountedFromTheStartOfTheRange) {
	const Names expected { { "first.one", 1001 }, { "first.last", 2000 }, { "second.one", 3005 } };
	EXPECT_EQ(expected, load(R"(<storages>
		<range start="1000" end="2000"><storage name="first.one" key="1" /><storage name="first.last" key="1000" /></range>
		<range start="3000" end="4000"><storage name="second.one" key="5" /></range>
	</storages>)"));
}

TEST_F(StoragesTest, AKeyOutOfItsRangeIsNotUsed) {
	const Names expected { { "good", 1000 } };
	EXPECT_EQ(expected, load(R"(<storages><range start="1000" end="2000">
		<storage name="after.the.end" key="1001" />
		<storage name="too.big" key="4294967295" />
		<storage name="good" key="0" />
	</range></storages>)"));
}

TEST_F(StoragesTest, WhatOnlyLooksWrongIsStillUsed) {
	const Names expected { { "Upper", 1001 }, { "twice", 1003 }, { "inside", 1501 } };
	EXPECT_EQ(expected, load(R"(<storages>
		<range start="1000" end="2000"><storage name="Upper" key="1" /><storage name="twice" key="2" /><storage name="twice" key="3" /></range>
		<range start="1500" end="1600"><storage name="inside" key="1" /></range>
	</storages>)"));
}

TEST_F(StoragesTest, ANewLoadReplacesTheNames) {
	load(R"(<storages><range start="1" end="9"><storage name="old" key="1" /></range></storages>)");
	const Names expected { { "new", 2 } };
	EXPECT_EQ(expected, load(R"(<storages><range start="1" end="9"><storage name="new" key="1" /></range></storages>)"));
}
