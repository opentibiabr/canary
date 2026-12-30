/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/vocations/vocation.hpp"

#include <gtest/gtest.h>

#include "config/configmanager.hpp"
#include "../../shared/imbuements/imbuements_test_fixture.hpp"

TEST(VocationSkillTriesTest, TheSameLevelAlwaysNeedsTheSameTries) {
	Vocation vocation(1);

	// 50 * 2^27 does not fit in 32 bits.
	constexpr uint64_t triesOfLevel38 = 6710886400;
	EXPECT_EQ(triesOfLevel38, vocation.getReqSkillTries(SKILL_CLUB, 38));
	EXPECT_EQ(triesOfLevel38, vocation.getReqSkillTries(SKILL_CLUB, 38));
}

TEST(VocationSkillTriesTest, TheTotalDoesNotDependOnEarlierQuestions) {
	Vocation asked(1);
	Vocation fresh(1);

	(void)asked.getReqSkillTries(SKILL_CLUB, 38);

	// 50 * (2^28 - 1), the sum of the levels 11 to 38.
	EXPECT_EQ(absl::uint128(13421772750), fresh.getTotalSkillTries(SKILL_CLUB, 38));
	EXPECT_EQ(absl::uint128(13421772750), asked.getTotalSkillTries(SKILL_CLUB, 38));
}

class VocationReloadTest : public test::imbuements::ImbuementsTestBase { };

TEST_F(VocationReloadTest, AFailedReloadKeepsTheVocations) {
	const auto before = g_vocations().getVocation(1);
	ASSERT_NE(nullptr, before);

	(void)g_configManager().setConfigFileLua("tests/fixture/config/missing_core_test.lua");
	ASSERT_TRUE(g_configManager().reload());

	EXPECT_FALSE(g_vocations().reload());
	EXPECT_EQ(before, g_vocations().getVocation(1));
	EXPECT_EQ(1, g_vocations().getVocationId("test vocation"));
}

TEST_F(VocationReloadTest, AGoodReloadReplacesTheVocations) {
	const auto before = g_vocations().getVocation(1);

	ASSERT_TRUE(g_vocations().reload());

	EXPECT_NE(before, g_vocations().getVocation(1));
	EXPECT_EQ(1U, g_vocations().getVocations().size());
}
