/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "database/world_schema.hpp"
#include "test_database.hpp"

namespace {
	constexpr auto MAIN = "canary_test_main_world";
	constexpr auto SECOND = "canary_test_second_world";
	constexpr uint32_t FIRST_ID = world_schema::PLAYER_IDS_PER_WORLD;

	int64_t number(const std::string &query) {
		const auto result = g_database().storeQuery(fmt::format("SELECT ({}) AS `value`", query));
		return result ? result->getNumber<int64_t>("value") : -1;
	}

	void run(const std::string &query) {
		ASSERT_TRUE(g_database().executeQuery(query)) << query;
	}
}

class WorldSchemaDBTest : public ::testing::Test {
protected:
	static void SetUpTestSuite() {
		TestDatabase::init();
	}

	void SetUp() override {
		TestDatabase::createDatabase(MAIN);
		TestDatabase::createDatabase(SECOND);
		version = static_cast<int32_t>(number(fmt::format("SELECT `value` FROM `{}`.`server_config` WHERE `config` = 'db_version'", MAIN)));
	}

	void TearDown() override {
		g_database().executeQuery(fmt::format("DROP DATABASE IF EXISTS `{}`", SECOND));
		g_database().executeQuery(fmt::format("DROP DATABASE IF EXISTS `{}`", MAIN));
	}

	const world_schema::World second { SECOND, MAIN, 1 };
	int32_t version = 0;
};

TEST_F(WorldSchemaDBTest, ANewDatabaseUsesTheAccountsOfTheMainWorld) {
	run(fmt::format("INSERT INTO `{}`.`accounts` (`id`, `name`, `email`, `password`, `coins`) VALUES (50, 'shared', '@shared', '', 10)", MAIN));
	world_schema::prepare(second, version);

	// The coins are the same in both, also inside the UPDATE of the game.
	run(fmt::format("UPDATE `{}`.`accounts` SET `coins` = `coins` + 5 WHERE `id` = 50", SECOND));
	EXPECT_EQ(15, number(fmt::format("SELECT `coins` FROM `{}`.`accounts` WHERE `id` = 50", MAIN)));

	// A new character has an id of its world and an account of the main one.
	run(fmt::format("INSERT INTO `{}`.`players` (`name`, `account_id`, `conditions`) VALUES ('Second Hero', 50, '')", SECOND));
	EXPECT_GT(number(fmt::format("SELECT `id` FROM `{}`.`players` WHERE `name` = 'Second Hero'", SECOND)), FIRST_ID);
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players` WHERE `name` = 'Second Hero'", MAIN)));
	EXPECT_FALSE(g_database().executeQuery(fmt::format("INSERT INTO `{}`.`players` (`name`, `account_id`, `conditions`) VALUES ('Nobody', 999, '')", SECOND)));

	// A character of the second world bans an account, and the VIP list of the world uses the groups of the account.
	run(fmt::format("INSERT INTO `{0}`.`account_bans` (`account_id`, `reason`, `banned_at`, `expires_at`, `banned_by`) SELECT 50, 'test', 1, 0, `id` FROM `{0}`.`players` WHERE `name` = 'Second Hero'", SECOND));
	EXPECT_EQ(1, number(fmt::format("SELECT COUNT(*) FROM `{}`.`account_bans`", MAIN)));
	run(fmt::format("INSERT INTO `{0}`.`account_vipgrouplist` (`account_id`, `player_id`, `vipgroup_id`) SELECT 50, `id`, (SELECT MIN(`id`) FROM `{0}`.`account_vipgroups` WHERE `account_id` = 50) FROM `{0}`.`players` WHERE `name` = 'Second Hero'", SECOND));

	// Deleting the account in the main world deletes its characters in the second one.
	run(fmt::format("DELETE FROM `{}`.`accounts` WHERE `id` = 50", MAIN));
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players` WHERE `account_id` = 50", SECOND)));
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`account_vipgrouplist`", SECOND)));
}

TEST_F(WorldSchemaDBTest, TheGodOfTheNewDatabaseNeedsTheSameOneInTheMainWorld) {
	run(fmt::format("DELETE FROM `{}`.`players` WHERE `name` = 'GOD'", MAIN));
	world_schema::prepare(second, version);

	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players` WHERE `group_id` > 1", SECOND)));
	EXPECT_EQ(FIRST_ID + 1, number(fmt::format("SELECT `id` FROM `{}`.`players` WHERE `name` = 'Rook Sample'", SECOND)));
}

TEST_F(WorldSchemaDBTest, StartingAgainKeepsTheCharactersAndFollowsTheMainWorld) {
	world_schema::prepare(second, version);
	run(fmt::format("UPDATE `{}`.`players` SET `lastlogin` = 1", SECOND));
	const auto characters = number(fmt::format("SELECT COUNT(*) FROM `{}`.`players`", SECOND));

	// The main world received a migration that adds a column.
	run(fmt::format("ALTER TABLE `{}`.`accounts` ADD `new_column` INT NOT NULL DEFAULT 7", MAIN));
	world_schema::prepare(second, version);

	EXPECT_EQ(characters, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players`", SECOND)));
	EXPECT_EQ(7, number(fmt::format("SELECT `new_column` FROM `{}`.`accounts` WHERE `id` = 1", SECOND)));
}

TEST_F(WorldSchemaDBTest, RefusesWhatWouldLoseOrMixData) {
	EXPECT_THROW(world_schema::prepare(second, version + 1), std::runtime_error);
	EXPECT_THROW(world_schema::prepare({ SECOND, "canary_test_missing", 1 }, version), std::runtime_error);

	run(fmt::format("UPDATE `{}`.`players` SET `lastlogin` = 1 WHERE `id` = 1", SECOND));
	EXPECT_THROW(world_schema::prepare(second, version), std::runtime_error);
	EXPECT_EQ(1, number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = '{}' AND `TABLE_NAME` = 'accounts' AND `TABLE_TYPE` = 'BASE TABLE'", SECOND)));

	run(fmt::format("UPDATE `{}`.`players` SET `lastlogin` = 0", SECOND));
	world_schema::prepare(second, version);
	// The number of a world cannot change, and an additional world is not a main one.
	EXPECT_THROW(world_schema::prepare({ SECOND, MAIN, 2 }, version), std::runtime_error);
	EXPECT_THROW(world_schema::prepare({ MAIN, SECOND, 2 }, version), std::runtime_error);
}
