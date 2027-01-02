/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <memory>
#endif

#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "injection_fixture.hpp"

class PlayerFlagsTest : public testing::Test {
protected:
	void SetUp() override {
		m_player->setGroup(m_group);
		m_other->setGroup(m_group);
	}

private:
	InjectionFixture m_injection;

protected:
	std::shared_ptr<Group> m_group = std::make_shared<Group>();
	std::shared_ptr<Player> m_player = std::make_shared<Player>();
	std::shared_ptr<Player> m_other = std::make_shared<Player>();
};

TEST_F(PlayerFlagsTest, AFlagChangesOnlyForThePlayer) {
	m_group->id = 1;
	m_group->name = "player";

	m_player->setFlag(PlayerFlags_t::HasInfiniteMana);
	EXPECT_TRUE(m_player->hasFlag(PlayerFlags_t::HasInfiniteMana));
	EXPECT_FALSE(m_other->hasFlag(PlayerFlags_t::HasInfiniteMana));
	EXPECT_FALSE(m_group->flags[Groups::getFlagNumber(PlayerFlags_t::HasInfiniteMana)]);

	// The rest of the group is the same.
	EXPECT_EQ(1, m_player->getGroup()->id);
	EXPECT_EQ("player", m_player->getGroup()->name);

	m_player->removeFlag(PlayerFlags_t::HasInfiniteMana);
	EXPECT_FALSE(m_player->hasFlag(PlayerFlags_t::HasInfiniteMana));
}

TEST_F(PlayerFlagsTest, AFlagOfTheGroupIsRemovedOnlyFromThePlayer) {
	m_group->flags[Groups::getFlagNumber(PlayerFlags_t::CannotBeMuted)] = true;

	m_player->removeFlag(PlayerFlags_t::CannotBeMuted);
	EXPECT_FALSE(m_player->hasFlag(PlayerFlags_t::CannotBeMuted));
	EXPECT_TRUE(m_other->hasFlag(PlayerFlags_t::CannotBeMuted));
}

TEST_F(PlayerFlagsTest, TheGroupIsNotCopiedWhenNothingChanges) {
	m_player->removeFlag(PlayerFlags_t::CannotBeMuted);
	EXPECT_EQ(m_group, m_player->getGroup());
}

TEST_F(PlayerFlagsTest, AFlagThatDoesNotExistIsIgnored) {
	for (const auto flag : { PlayerFlags_t::FlagLast, static_cast<PlayerFlags_t>(0xFF) }) {
		m_player->setFlag(flag);
		m_player->removeFlag(flag);
		EXPECT_FALSE(m_player->hasFlag(flag));
	}
	EXPECT_EQ(m_group, m_player->getGroup());
}
