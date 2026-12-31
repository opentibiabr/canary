/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "io/functions/iologindata_load_player.hpp"
#include "test_env.hpp"

namespace {
	constexpr uint32_t ACCOUNT = 2000000001;
	constexpr uint32_t FRIEND = 2000000001;

	void createAccount() {
		ASSERT_TRUE(g_database().executeQuery(fmt::format("INSERT INTO `accounts` (`id`, `name`, `email`, `password`) VALUES ({}, 'vip_groups', '', '')", ACCOUNT)));
		ASSERT_TRUE(g_database().executeQuery(fmt::format("INSERT INTO `players` (`id`, `name`, `account_id`, `conditions`) VALUES ({}, 'Vip Friend', {}, '')", FRIEND, ACCOUNT)));
	}

	std::shared_ptr<Player> login() {
		auto player = std::make_shared<Player>();
		player->setGroup(std::make_shared<Group>());
		EXPECT_TRUE(player->setAccount(ACCOUNT));
		IOLoginDataLoad::loadPlayerVip(player, g_database().storeQuery("SELECT 1 AS `any`"));
		return player;
	}

	uint8_t groupId(const std::shared_ptr<Player> &player, const std::string &name) {
		const auto &group = player->vip().getGroupByName(name);
		return group ? group->id : 0;
	}
}

class VipGroupsDBTest : public ::testing::Test {
protected:
	static void SetUpTestSuite() {
		TestDatabase::init();
	}
};

// The ids of the database are not repeated between accounts, so the groups of a new account never have the ids 1, 2 and 3.
TEST_F(VipGroupsDBTest, TheChangesOfTheGroupsAreThereAfterTheNextLogin) {
	databaseTest(g_database(), [] {
		createAccount();
		ASSERT_TRUE(g_database().executeQuery(fmt::format("INSERT INTO `account_viplist` (`account_id`, `player_id`) VALUES ({}, {})", ACCOUNT, FRIEND)));

		auto player = login();
		ASSERT_EQ(3, player->vip().getGroups().size());
		player->vip().addGroup("Hunt");
		player->vip().addGroup("Trade");
		player->vip().edit(FRIEND, "", 0, false, { groupId(player, "Friends"), groupId(player, "Hunt") });

		player = login();
		EXPECT_EQ(5, player->vip().getGroups().size());
		EXPECT_EQ((std::vector<uint8_t> { groupId(player, "Friends"), groupId(player, "Hunt") }), player->vip().getGroupsIdGuidBelongs(FRIEND));
		player->vip().edit(FRIEND, "", 0, false, { groupId(player, "Hunt") });
		EXPECT_EQ(std::vector<uint8_t> { groupId(player, "Hunt") }, player->vip().getGroupsIdGuidBelongs(FRIEND));
		player->vip().editGroup(groupId(player, "Hunt"), "Boss");
		player->vip().removeGroup(groupId(player, "Trade"));

		player = login();
		EXPECT_EQ(4, player->vip().getGroups().size());
		EXPECT_NE(0, groupId(player, "Boss"));
		EXPECT_EQ(0, groupId(player, "Trade"));
		EXPECT_EQ(std::vector<uint8_t> { groupId(player, "Boss") }, player->vip().getGroupsIdGuidBelongs(FRIEND));
	})();
}

TEST_F(VipGroupsDBTest, TwoCharactersOfTheAccountCreateGroupsAtTheSameTime) {
	databaseTest(g_database(), [] {
		createAccount();
		const auto first = login();
		const auto second = login();
		first->vip().addGroup("First");
		second->vip().addGroup("Second");
		first->vip().addGroup("Both");
		second->vip().addGroup("Both");
		for (const auto* name : { "A", "B", "C" }) { // the account has six groups, and each character sees five
			first->vip().addGroup(name);
			second->vip().addGroup(std::string("Not ") + name);
		}

		const auto player = login();
		EXPECT_EQ(8, player->vip().getGroups().size());
		for (const auto* name : { "First", "Second", "Both", "A", "Not A" }) {
			EXPECT_NE(0, groupId(player, name)) << name;
		}
		EXPECT_EQ(0, groupId(first, "B"));
		EXPECT_EQ(0, groupId(second, "Not B"));
	})();
}
