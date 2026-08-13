/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/players/player.hpp"
#include "injection_fixture.hpp"

class ConcoctionStateTest : public ::testing::Test {
private:
	InjectionFixture fixture_ {};
};

TEST_F(ConcoctionStateTest, PreservesFullEffectDurationAndRemovesExpiredState) {
	auto player = std::make_shared<Player>();

	player->updateConcoction(Concoction_t::StrikeEnhancement, 70000);
	ASSERT_EQ(player->getActiveConcoctions().size(), 1);
	EXPECT_EQ(player->getActiveConcoctions().at(Concoction_t::StrikeEnhancement), 70000U);
	EXPECT_TRUE(player->isConcoctionActive(Concoction_t::StrikeEnhancement));

	player->updateConcoction(Concoction_t::StrikeEnhancement, 0);
	EXPECT_TRUE(player->getActiveConcoctions().empty());
	EXPECT_FALSE(player->isConcoctionActive(Concoction_t::StrikeEnhancement));
}

TEST_F(ConcoctionStateTest, StoresCooldownExpirationIndependentlyFromActiveEffects) {
	auto player = std::make_shared<Player>();
	constexpr uint64_t expiresAt = std::numeric_limits<uint32_t>::max() + uint64_t { 500 };

	player->updateConcoctionCooldown(Concoction_t::CharmUpgrade, expiresAt);

	ASSERT_EQ(player->getConcoctionCooldowns().size(), 1);
	EXPECT_EQ(player->getConcoctionCooldowns().at(Concoction_t::CharmUpgrade), expiresAt);
	EXPECT_TRUE(player->getActiveConcoctions().empty());

	player->updateConcoctionCooldown(Concoction_t::CharmUpgrade, 0);
	EXPECT_TRUE(player->getConcoctionCooldowns().empty());
}
