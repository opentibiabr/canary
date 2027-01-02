/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/management/waitlist.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <fstream>
	#include <memory>
	#include <random>
	#include <string>
	#include <vector>

	#include <fmt/format.h>
#endif

#include "config/configmanager.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "injection_fixture.hpp"
#include "items/item.hpp"

namespace {
	constexpr int64_t NOW = 1'000'000;
	constexpr bool PREMIUM = true;
	constexpr bool REGULAR = false;
}

TEST(LoginQueueTest, KeepsPremiumPlayersBeforeTheOthers) {
	LoginQueue queue;

	EXPECT_EQ(1, queue.join(1, REGULAR, NOW));
	EXPECT_EQ(2, queue.join(2, REGULAR, NOW));
	EXPECT_EQ(1, queue.join(3, PREMIUM, NOW));
	EXPECT_EQ(2, queue.join(4, PREMIUM, NOW));

	EXPECT_EQ(1, queue.getPlace(3));
	EXPECT_EQ(2, queue.getPlace(4));
	EXPECT_EQ(3, queue.getPlace(1));
	EXPECT_EQ(4, queue.getPlace(2));
	EXPECT_EQ(0, queue.getPlace(5));
}

TEST(LoginQueueTest, KeepsThePlaceOfAPlayerThatTriesAgain) {
	LoginQueue queue;
	queue.join(1, REGULAR, NOW);
	queue.join(2, REGULAR, NOW);

	EXPECT_EQ(1, queue.join(1, REGULAR, NOW + 1000));
	EXPECT_EQ(2, queue.getPlace(2));
}

TEST(LoginQueueTest, MovesAPlayerWhosePremiumStatusChanged) {
	LoginQueue queue;
	queue.join(1, REGULAR, NOW);
	queue.join(2, REGULAR, NOW);

	EXPECT_EQ(1, queue.join(2, PREMIUM, NOW));
	EXPECT_EQ(2, queue.getPlace(1));

	EXPECT_EQ(2, queue.join(2, REGULAR, NOW));
	EXPECT_EQ(1, queue.getPlace(1));
}

TEST(LoginQueueTest, RemovesAPlayerThatDidNotTryAgainInTime) {
	LoginQueue queue;
	queue.join(1, PREMIUM, NOW);
	queue.join(2, REGULAR, NOW);
	queue.join(3, REGULAR, NOW + 1);

	// The first places have 5 seconds to try again, and 15 more.
	queue.removeExpired(NOW + 19'999);
	EXPECT_EQ(3, queue.getPlace(3));

	queue.removeExpired(NOW + 20'000);
	EXPECT_EQ(0, queue.getPlace(1));
	EXPECT_EQ(0, queue.getPlace(2));
	EXPECT_EQ(1, queue.getPlace(3));

	queue.removeExpired(NOW + 20'001);
	EXPECT_TRUE(queue.empty());
}

TEST(LoginQueueTest, GivesMoreTimeToTheLastPlaces) {
	EXPECT_EQ(5, WaitingList::getTime(4));
	EXPECT_EQ(10, WaitingList::getTime(5));
	EXPECT_EQ(10, WaitingList::getTime(9));
	EXPECT_EQ(20, WaitingList::getTime(10));
	EXPECT_EQ(20, WaitingList::getTime(19));
	EXPECT_EQ(60, WaitingList::getTime(20));
	EXPECT_EQ(60, WaitingList::getTime(49));
	EXPECT_EQ(120, WaitingList::getTime(50));
}

// A server with place for two players, and both places taken.
class WaitingListTest : public ::testing::Test {
protected:
	void SetUp() override {
		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The player creates an inbox, which needs an item type.
			items.emplace_back();
		}

		m_previousConfig = g_configManager().getConfigFileLua();
		std::random_device random;
		std::filesystem::path candidate;
		do {
			candidate = std::filesystem::current_path() / fmt::format("canary_login_queue_test_{:08x}", random());
		} while (!std::filesystem::create_directory(candidate));
		m_directory = candidate;
		loadConfig(static_cast<int>(g_game().getPlayersOnline()) + 2);

		m_online = { createPlayer(1, "Online One"), createPlayer(2, "Online Two") };
		for (const auto &player : m_online) {
			player->setID();
			g_game().addPlayer(player);
		}
	}

	void TearDown() override {
		for (const auto &player : m_online) {
			g_game().removePlayer(player);
		}
		m_online.clear();
		if (!m_directory.empty()) {
			loadConfig(0);
			(void)g_configManager().setConfigFileLua(m_previousConfig);
			std::error_code error;
			std::filesystem::remove_all(m_directory, error);
		}
		Item::items.getItems().resize(m_originalItemCount);
	}

	void loadConfig(int maxPlayers) const {
		const auto config = m_directory / "config.lua";
		std::ofstream(config) << "maxPlayers = " << maxPlayers << "\nfreePremium = false\n";
		(void)g_configManager().setConfigFileLua(config.string());
		ASSERT_TRUE(g_configManager().reload());
	}

	static std::shared_ptr<Player> createPlayer(uint32_t guid, const std::string &name) {
		auto player = std::make_shared<Player>();
		player->setName(name);
		player->setGUID(guid);
		player->setGroup(std::make_shared<Group>());
		return player;
	}

	static std::shared_ptr<Player> createPremiumPlayer(uint32_t guid, const std::string &name) {
		auto player = createPlayer(guid, name);
		player->setFlag(PlayerFlags_t::IsAlwaysPremium);
		return player;
	}

	void logout() {
		ASSERT_FALSE(m_online.empty());
		g_game().removePlayer(m_online.back());
		m_online.pop_back();
	}

private:
	InjectionFixture m_injection;
	std::filesystem::path m_directory;
	std::string m_previousConfig;
	std::size_t m_originalItemCount = 0;
	std::vector<std::shared_ptr<Player>> m_online;
};

TEST_F(WaitingListTest, GivesTheFreePlaceToTheFirstOfTheQueue) {
	WaitingList waitingList;
	const auto first = createPlayer(10, "First");
	const auto second = createPlayer(11, "Second");

	EXPECT_FALSE(waitingList.clientLogin(first));
	EXPECT_FALSE(waitingList.clientLogin(second));
	EXPECT_EQ(1, waitingList.getClientSlot(first));
	EXPECT_EQ(2, waitingList.getClientSlot(second));

	logout();
	EXPECT_FALSE(waitingList.clientLogin(second));
	EXPECT_TRUE(waitingList.clientLogin(first));
	EXPECT_EQ(0, waitingList.getClientSlot(first));
	EXPECT_EQ(1, waitingList.getClientSlot(second));
}

TEST_F(WaitingListTest, CountsThePlacesRightAfterAPremiumPlayerEnters) {
	WaitingList waitingList;
	const auto premium = createPremiumPlayer(10, "Premium");
	const auto regular = createPlayer(11, "Regular");

	EXPECT_FALSE(waitingList.clientLogin(regular));
	EXPECT_FALSE(waitingList.clientLogin(premium));
	EXPECT_EQ(1, waitingList.getClientSlot(premium));
	EXPECT_EQ(2, waitingList.getClientSlot(regular));

	logout();
	EXPECT_TRUE(waitingList.clientLogin(premium));

	// The premium player left the queue, so the other player is the first now and gets the free place.
	EXPECT_EQ(1, waitingList.getClientSlot(regular));
	EXPECT_TRUE(waitingList.clientLogin(regular));
}

TEST_F(WaitingListTest, RemovesAPlayerThatDoesNotNeedToWaitAnymore) {
	WaitingList waitingList;
	const auto first = createPlayer(10, "First");
	const auto second = createPlayer(11, "Second");
	EXPECT_FALSE(waitingList.clientLogin(first));
	EXPECT_FALSE(waitingList.clientLogin(second));

	first->setFlag(PlayerFlags_t::CanAlwaysLogin);
	EXPECT_TRUE(waitingList.clientLogin(first));
	EXPECT_EQ(1, waitingList.getClientSlot(second));
}

TEST_F(WaitingListTest, AcceptsAChangeOfPremiumStatusWhileWaiting) {
	WaitingList waitingList;
	const auto first = createPlayer(10, "First");
	const auto second = createPlayer(11, "Second");
	EXPECT_FALSE(waitingList.clientLogin(first));
	EXPECT_FALSE(waitingList.clientLogin(second));

	second->setFlag(PlayerFlags_t::IsAlwaysPremium);
	EXPECT_FALSE(waitingList.clientLogin(second));
	EXPECT_EQ(1, waitingList.getClientSlot(second));
	EXPECT_EQ(2, waitingList.getClientSlot(first));

	second->removeFlag(PlayerFlags_t::IsAlwaysPremium);
	EXPECT_FALSE(waitingList.clientLogin(second));
	EXPECT_EQ(1, waitingList.getClientSlot(first));
	EXPECT_EQ(2, waitingList.getClientSlot(second));
}
