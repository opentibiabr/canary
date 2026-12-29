/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/text_encoding.hpp"

#include <gtest/gtest.h>

TEST(GuiTextEncodingTest, KeepsValidUtf8) {
	EXPECT_EQ("", gui::toUtf8(""));
	EXPECT_EQ("plain", gui::toUtf8("plain"));
	EXPECT_EQ("Ol\xC3\xA1 \xF0\x9F\x98\x80", gui::toUtf8("Ol\xC3\xA1 \xF0\x9F\x98\x80"));
}

TEST(GuiTextEncodingTest, ReadsInvalidUtf8AsLatin1) {
	EXPECT_EQ("Ol\xC3\xA1", gui::toUtf8("Ol\xE1"));
	EXPECT_EQ("\xC3\xA7\xC3\xA3o", gui::toUtf8("\xE7\xE3o"));
	// Overlong encoding of '/'.
	EXPECT_EQ("\xC3\x80\xC2\xAF", gui::toUtf8("\xC0\xAF"));
}

TEST(GuiTextEncodingTest, ConvertsUtf8ToLatin1AndReplacesTheRest) {
	EXPECT_EQ("Manuten\xE7\xE3o", gui::utf8ToLatin1("Manuten\xC3\xA7\xC3\xA3o"));
	EXPECT_EQ("a?b", gui::utf8ToLatin1("a\xE2\x82\xAC"
	                                   "b"));
	EXPECT_EQ("a?", gui::utf8ToLatin1("a\xC3"));
}
