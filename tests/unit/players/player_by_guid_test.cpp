/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/player.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
	#include <vector>
	#include <fmt/format.h>
#endif

#include "game/game.hpp"
#include "injection_fixture.hpp"
#include "items/item.hpp"

class PlayerByGuidTest : public ::testing::Test {
protected:
	void SetUp() override {
		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The player creates an inbox, which needs an item type.
			items.emplace_back();
		}
	}

	void TearDown() override {
		for (const auto &player : m_online) {
			g_game().removePlayer(player);
		}
		m_online.clear();
		Item::items.getItems().resize(m_originalItemCount);
	}

	std::shared_ptr<Player> enter(uint32_t guid) {
		auto player = std::make_shared<Player>();
		player->setName(fmt::format("Guid {}", guid));
		player->setGUID(guid);
		player->setID();
		g_game().addPlayer(player);
		m_online.emplace_back(player);
		return player;
	}

	static void leave(const std::shared_ptr<Player> &player) {
		g_game().removePlayer(player);
	}

private:
	InjectionFixture m_injection;
	std::size_t m_originalItemCount = 0;
	std::vector<std::shared_ptr<Player>> m_online;
};

TEST_F(PlayerByGuidTest, FindsAPlayerOnlyWhileOnline) {
	const auto player = enter(920001);
	const auto other = enter(920002);

	EXPECT_EQ(player, g_game().getPlayerByGUID(920001));
	EXPECT_EQ(other, g_game().getPlayerByGUID(920002));
	EXPECT_EQ(nullptr, g_game().getPlayerByGUID(920003));

	leave(player);
	EXPECT_EQ(nullptr, g_game().getPlayerByGUID(920001));
	EXPECT_EQ(other, g_game().getPlayerByGUID(920002));
}

TEST_F(PlayerByGuidTest, DoesNotTakeAnIdForAGuid) {
	const auto player = enter(920001);

	EXPECT_EQ(nullptr, g_game().getPlayerByGUID(player->getID()));
}

TEST_F(PlayerByGuidTest, DoesNotFindAPlayerWithoutGuid) {
	enter(0);

	EXPECT_EQ(nullptr, g_game().getPlayerByGUID(0));
}
