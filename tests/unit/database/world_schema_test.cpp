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

using namespace world_schema;

TEST(WorldSchemaTest, FindsTheTableThatAStatementChanges) {
	const std::vector<std::pair<std::string, std::string>> statements {
		{ "UPDATE `accounts` SET `coins` = 1", "accounts" },
		{ "update accounts a set a.coins = 1", "accounts" },
		{ "INSERT INTO `coins_transactions` (`id`) VALUES (1)", "coins_transactions" },
		{ "INSERT IGNORE INTO `kv_store` VALUES ('accounts')", "kv_store" },
		{ "REPLACE INTO ip_bans VALUES (1)", "ip_bans" },
		{ "DELETE FROM `account_bans`", "account_bans" },
		{ "DELETE a FROM `accounts` a JOIN `players` p ON p.`account_id` = a.`id`", "accounts" },
		{ "TRUNCATE TABLE `account_sessions`", "account_sessions" },
		{ "\n\t\tALTER TABLE `accounts`\n\t\tADD `house_bid_id` int", "accounts" },
		{ "ALTER TABLE `canary`.`accounts` ADD `x` int", "accounts" },
		{ "CREATE TABLE IF NOT EXISTS `store_history` (`id` int)", "store_history" },
		{ "DROP TABLE IF EXISTS `player_misc`", "player_misc" },
		{ "CREATE UNIQUE INDEX `accounts` ON `players` (`name`)", "players" },
		{ "CREATE TRIGGER `new_account` AFTER INSERT ON `accounts` FOR EACH ROW SET @x = 1", "accounts" },
		{ "-- comment\n/* accounts */ UPDATE `players` SET `level` = 1", "players" },
		{ "SELECT * FROM `accounts`", "" },
		{ "SET @accounts = 1", "" },
		{ "DROP TRIGGER IF EXISTS `accounts`", "" },
		{ "UPDATE", "" },
		{ "", "" },
	};
	for (const auto &[statement, table] : statements) {
		EXPECT_EQ(table, changedTable(statement)) << statement;
	}
}

TEST(WorldSchemaTest, OnlyTheTablesOfTheAccountAreShared) {
	EXPECT_TRUE(isSharedTable("accounts"));
	EXPECT_TRUE(isSharedTable("Account_Bans"));
	EXPECT_FALSE(isSharedTable("players"));
	EXPECT_FALSE(isSharedTable("account_viplist"));
	EXPECT_FALSE(isSharedTable("account_vipgrouplist"));
	EXPECT_FALSE(isSharedTable("server_config"));
	EXPECT_FALSE(isSharedTable(""));
}

TEST(WorldSchemaTest, RefusesAnInvalidConfiguration) {
	EXPECT_EQ("", configurationError({ "second-world", "otservbr-global", 1 }));
	EXPECT_EQ("", configurationError({ "second", "main", MAX_WORLD_ID }));
	EXPECT_NE("", configurationError({ "main", "main", 1 }));
	EXPECT_NE("", configurationError({ "Main", "main", 1 }));
	EXPECT_NE("", configurationError({ "second", "main", 0 }));
	EXPECT_NE("", configurationError({ "second", "main", MAX_WORLD_ID + 1 }));
	EXPECT_NE("", configurationError({ "second", "main`.`x", 1 }));
	EXPECT_NE("", configurationError({ "", "main", 1 }));
}

TEST(WorldSchemaTest, ATableOfTheWorldUsesTheAccountsOfTheMainOne) {
	const auto create = tableOfWorld(
		"CREATE TABLE `players` (\n  `id` int(11) NOT NULL AUTO_INCREMENT,\n  `note` varchar(9) DEFAULT 'accounts',\n"
		"  CONSTRAINT `a` FOREIGN KEY (`account_id`) REFERENCES `accounts` (`id`),\n"
		"  CONSTRAINT `b` FOREIGN KEY (`guild_id`) REFERENCES `guilds` (`id`)\n) ENGINE=InnoDB AUTO_INCREMENT=8 DEFAULT CHARSET=utf8",
		"players", { "second", "main", 1 }
	);
	EXPECT_EQ(
		"CREATE TABLE `second`.`players` (\n  `id` int(11) NOT NULL AUTO_INCREMENT,\n  `note` varchar(9) DEFAULT 'accounts',\n"
		"  CONSTRAINT `a` FOREIGN KEY (`account_id`) REFERENCES `main`.`accounts` (`id`),\n"
		"  CONSTRAINT `b` FOREIGN KEY (`guild_id`) REFERENCES `guilds` (`id`)\n) ENGINE=InnoDB DEFAULT CHARSET=utf8",
		create
	);
}

TEST(WorldSchemaTest, TheMainDatabaseMayHaveTheNameOfATable) {
	EXPECT_EQ(
		"CREATE TABLE `second`.`list` (FOREIGN KEY (`group`) REFERENCES `accounts`.`account_vipgroups` (`id`), FOREIGN KEY (`account`) REFERENCES `accounts`.`accounts` (`id`))",
		tableOfWorld("CREATE TABLE `list` (FOREIGN KEY (`group`) REFERENCES `account_vipgroups` (`id`), FOREIGN KEY (`account`) REFERENCES `accounts` (`id`))", "list", { "second", "accounts", 1 })
	);
}
