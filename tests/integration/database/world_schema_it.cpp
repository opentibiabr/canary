/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "config/configmanager.hpp"
#include "database/databasemanager.hpp"
#include "database/world_schema.hpp"
#include "io/iologindata.hpp"
#include "test_database.hpp"

namespace {
	constexpr auto MAIN = "canary_test_main_world";
	constexpr auto SECOND = "canary_test_second_world";
	constexpr uint32_t FIRST_ID = world_schema::PLAYER_IDS_PER_WORLD;
	const world_schema::World second { SECOND, MAIN, 1 };

	int64_t number(const std::string &query) {
		const auto result = g_database().storeQuery(fmt::format("SELECT ({}) AS `value`", query));
		return result ? result->getNumber<int64_t>("value") : -1;
	}

	int32_t mainVersion() {
		return static_cast<int32_t>(number(fmt::format("SELECT `value` FROM `{}`.`server_config` WHERE `config` = 'db_version'", MAIN)));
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
		if (!TestDatabase::canCreateDatabase()) {
			GTEST_SKIP() << "Set TEST_DB_ALLOW_RESET=1 to let the test create its own databases.";
		}
		TestDatabase::createDatabase(MAIN);
		run(fmt::format("DROP DATABASE IF EXISTS `{}`", SECOND));
		run(fmt::format("CREATE DATABASE `{}` CHARACTER SET utf8", SECOND));
	}

	void TearDown() override {
		if (!TestDatabase::canCreateDatabase()) {
			return;
		}
		g_database().executeQuery(fmt::format("DROP DATABASE IF EXISTS `{}`", SECOND));
		g_database().executeQuery(fmt::format("DROP DATABASE IF EXISTS `{}`", MAIN));
	}
};

TEST_F(WorldSchemaDBTest, ANewDatabaseUsesTheAccountsOfTheMainWorld) {
	run(fmt::format("INSERT INTO `{}`.`accounts` (`id`, `name`, `email`, `password`, `coins`) VALUES (50, 'shared', '@shared', '', 10)", MAIN));
	world_schema::prepare(second, mainVersion());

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

	// The characters of both worlds add groups to the same account, within one limit.
	const auto addGroup = [](const char* database, const std::string &name) {
		run(fmt::format("USE `{}`", database));
		return IOLoginData::addVIPGroupEntry(50, name, true, 5);
	};
	const auto testDatabase = g_database().storeQuery("SELECT DATABASE() AS `name`")->getString("name");
	const auto hunt = addGroup(SECOND, "Hunt");
	EXPECT_NE(0, hunt);
	EXPECT_EQ(hunt, addGroup(MAIN, "Hunt"));
	EXPECT_NE(0, addGroup(MAIN, "Boss"));
	EXPECT_EQ(0, addGroup(SECOND, "Sixth"));
	run(fmt::format("USE `{}`", testDatabase));
	EXPECT_EQ(5, number(fmt::format("SELECT COUNT(*) FROM `{}`.`account_vipgroups` WHERE `account_id` = 50", MAIN)));

	// Deleting the account in the main world deletes its characters in the second one.
	run(fmt::format("DELETE FROM `{}`.`accounts` WHERE `id` = 50", MAIN));
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players` WHERE `account_id` = 50", SECOND)));
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`account_vipgrouplist`", SECOND)));
}

TEST_F(WorldSchemaDBTest, TheNewWorldHasTheTablesOfTheMainOneWithoutTheRows) {
	// What a website adds to the main world.
	run(fmt::format("ALTER TABLE `{}`.`players` ADD `is_main` TINYINT NOT NULL DEFAULT 0", MAIN));
	run(fmt::format("CREATE TABLE `{}`.`site_settings` (`account_id` INT UNSIGNED NOT NULL PRIMARY KEY, FOREIGN KEY (`account_id`) REFERENCES `accounts` (`id`)) ENGINE = InnoDB", MAIN));
	world_schema::prepare(second, mainVersion());

	const auto columns = [](const char* database) {
		return number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`COLUMNS` WHERE `TABLE_SCHEMA` = '{}'", database));
	};
	EXPECT_EQ(columns(MAIN), columns(SECOND));
	EXPECT_EQ(mainVersion(), number(fmt::format("SELECT `value` FROM `{}`.`server_config` WHERE `config` = 'db_version'", SECOND)));

	// It starts with the same values as a database made from schema.sql, such as the one without Cyclopedia donations.
	EXPECT_LT(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`kv_store`", MAIN)));
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`kv_store` `m` LEFT JOIN `{}`.`kv_store` `s` ON `s`.`key_name` = `m`.`key_name` AND `s`.`value` = `m`.`value` WHERE `s`.`key_name` IS NULL", MAIN, SECOND)));

	// Only the god is there, with an id of this world. A new guild receives its ranks from the trigger.
	EXPECT_EQ(1, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players`", SECOND)));
	EXPECT_EQ(FIRST_ID + 1, number(fmt::format("SELECT `id` FROM `{}`.`players` WHERE `name` = 'GOD' AND `group_id` = 6", SECOND)));
	run(fmt::format("INSERT INTO `{0}`.`guilds` (`name`, `ownerid`, `creationdata`, `motd`) SELECT 'Test', `id`, 0, '' FROM `{0}`.`players`", SECOND));
	EXPECT_EQ(3, number(fmt::format("SELECT COUNT(*) FROM `{}`.`guild_ranks`", SECOND)));
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`guild_ranks`", MAIN)));
}

TEST_F(WorldSchemaDBTest, TheQuotesOfTheDatabaseServerDoNotMatter) {
	run("SET @test_sql_mode = @@SESSION.sql_mode");
	run("SET SESSION sql_mode = CONCAT(@@SESSION.sql_mode, ',ANSI_QUOTES')");
	run("SET SESSION sql_quote_show_create = 0");
	EXPECT_NO_THROW(world_schema::prepare(second, mainVersion()));
	EXPECT_EQ(1, number("SELECT @@SESSION.sql_mode LIKE '%ANSI_QUOTES%'"));
	run("SET SESSION sql_mode = @test_sql_mode");
	run("SET SESSION sql_quote_show_create = 1");

	EXPECT_EQ(1, number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`KEY_COLUMN_USAGE` WHERE `TABLE_SCHEMA` = '{}' AND `TABLE_NAME` = 'players' AND `REFERENCED_TABLE_SCHEMA` = '{}' AND `REFERENCED_TABLE_NAME` = 'accounts'", SECOND, MAIN)));
	EXPECT_EQ(1, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players`", SECOND)));
}

TEST_F(WorldSchemaDBTest, StartingAgainKeepsTheCharactersAndFollowsTheMainWorld) {
	world_schema::prepare(second, mainVersion());
	run(fmt::format("INSERT INTO `{}`.`players` (`name`, `account_id`, `conditions`) VALUES ('Second Hero', 1, '')", SECOND));

	// The main world received a migration that adds a column.
	run(fmt::format("ALTER TABLE `{}`.`accounts` ADD `new_column` INT NOT NULL DEFAULT 7", MAIN));
	world_schema::prepare(second, mainVersion());

	EXPECT_EQ(2, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players`", SECOND)));
	EXPECT_EQ(7, number(fmt::format("SELECT `new_column` FROM `{}`.`accounts` WHERE `id` = 1", SECOND)));
}

TEST_F(WorldSchemaDBTest, RefusesWhatWouldMixWorlds) {
	// The main world still misses a migration, so nothing is created or registered.
	EXPECT_THROW(world_schema::prepare(second, mainVersion() + 1), world_schema::SetupError);
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = '{}'", SECOND)));
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`server_config` WHERE `config` LIKE 'world%'", MAIN)));
	EXPECT_THROW(world_schema::prepare({ SECOND, "canary_test_missing", 1 }, mainVersion()), world_schema::SetupError);

	// A database that is used for something else stays as it is.
	run(fmt::format("CREATE TABLE `{}`.`players` (`id` INT)", SECOND));
	EXPECT_THROW(world_schema::prepare(second, mainVersion()), world_schema::SetupError);
	EXPECT_EQ(1, number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = '{}'", SECOND)));

	run(fmt::format("DROP TABLE `{}`.`players`", SECOND));

	// A view counts too: the setup would replace this one.
	run(fmt::format("CREATE VIEW `{}`.`accounts` AS SELECT 1 AS `own`", SECOND));
	EXPECT_THROW(world_schema::prepare(second, mainVersion()), world_schema::SetupError);
	EXPECT_EQ(1, number(fmt::format("SELECT `own` FROM `{}`.`accounts`", SECOND)));
	run(fmt::format("DROP VIEW `{}`.`accounts`", SECOND));

	// An imported character of the main world has an id of this world, or the next one would have it.
	for (const auto id : { FIRST_ID, FIRST_ID + 1 }) {
		run(fmt::format("INSERT INTO `{}`.`players` (`id`, `name`, `account_id`, `conditions`) VALUES ({}, 'Imported', 1, '')", MAIN, id));
		EXPECT_THROW(world_schema::prepare(second, mainVersion()), world_schema::SetupError) << id;
		run(fmt::format("DELETE FROM `{}`.`players` WHERE `id` = {}", MAIN, id));
	}

	world_schema::prepare(second, mainVersion());
	// The deleted character does not leave the main world with the ids of this one.
	run(fmt::format("INSERT INTO `{}`.`players` (`name`, `account_id`, `conditions`) VALUES ('Next Hero', 1, '')", MAIN));
	EXPECT_LT(number(fmt::format("SELECT `id` FROM `{}`.`players` WHERE `name` = 'Next Hero'", MAIN)), FIRST_ID);
	// The number of a world cannot change, and an additional world is not a main one.
	EXPECT_THROW(world_schema::prepare({ SECOND, MAIN, 2 }, mainVersion()), world_schema::SetupError);
	EXPECT_THROW(world_schema::prepare({ MAIN, SECOND, 2 }, mainVersion()), world_schema::SetupError);
}

TEST_F(WorldSchemaDBTest, RefusesAKnownWorldThatLostItsTables) {
	world_schema::prepare(second, mainVersion());
	run(fmt::format("DROP DATABASE `{}`", SECOND));
	run(fmt::format("CREATE DATABASE `{}` CHARACTER SET utf8", SECOND));
	EXPECT_THROW(world_schema::prepare(second, mainVersion()), world_schema::SetupError);

	// The message says to delete this row to create the world again.
	run(fmt::format("DELETE FROM `{}`.`server_config` WHERE `config` = 'world_schema:1'", MAIN));
	EXPECT_NO_THROW(world_schema::prepare(second, mainVersion()));
}

// The server reads the migrations of the folder in config.lua, and uses the database of the connection.
class WorldMigrationsDBTest : public WorldSchemaDBTest {
protected:
	void SetUp() override {
		WorldSchemaDBTest::SetUp();
		if (IsSkipped() || HasFatalFailure()) {
			return;
		}
		world_schema::prepare(second, mainVersion());
		folder = std::filesystem::current_path() / "build" / fmt::format("canary-world-migrations-{}", std::chrono::steady_clock::now().time_since_epoch().count());
		std::filesystem::create_directories(folder / "migrations");
		std::ofstream(folder / "config.lua") << "dataPackDirectory = \"" << folder.generic_string() << "\"\n";
		previousConfig = g_configManager().getConfigFileLua();
		g_configManager().setConfigFileLua((folder / "config.lua").string());
		ASSERT_TRUE(g_configManager().reload());
		const auto current = g_database().storeQuery("SELECT DATABASE() AS `name`");
		ASSERT_TRUE(current);
		previousDatabase = current->getString("name");
		run(fmt::format("USE `{}`", SECOND));
	}

	void TearDown() override {
		if (!previousDatabase.empty()) {
			g_database().executeQuery(fmt::format("USE `{}`", previousDatabase));
		}
		if (!previousConfig.empty()) {
			g_configManager().setConfigFileLua(previousConfig);
			EXPECT_TRUE(g_configManager().reload());
			std::error_code error;
			std::filesystem::remove_all(folder, error);
		}
		WorldSchemaDBTest::TearDown();
	}

	void writeMigration(int32_t number, std::initializer_list<std::string_view> statements) const {
		std::ofstream file(folder / "migrations" / fmt::format("{}.lua", number));
		file << "function onUpdateDatabase()\n";
		for (const auto statement : statements) {
			file << "\tdb.query([[" << statement << "]])\n";
		}
		file << "end\n";
	}

	void writeScript(int32_t number, std::string_view source) const {
		std::ofstream(folder / "migrations" / fmt::format("{}.lua", number)) << source;
	}

	static int32_t secondVersion() {
		return static_cast<int32_t>(number(fmt::format("SELECT `value` FROM `{}`.`server_config` WHERE `config` = 'db_version'", SECOND)));
	}

private:
	std::filesystem::path folder;
	std::string previousConfig;
	std::string previousDatabase;
};

TEST_F(WorldMigrationsDBTest, ARefusedMigrationIsNotRecorded) {
	const auto version = mainVersion();
	writeMigration(version + 1, { "UPDATE `players` INNER JOIN `accounts` ON `accounts`.`id` = `players`.`account_id` SET `players`.`level` = 9", "CREATE TABLE `after_refused` (`id` INT NOT NULL)" });
	writeMigration(version + 2, { "CREATE TABLE `of_next_version` (`id` INT NOT NULL)" });
	EXPECT_THROW(DatabaseManager::updateDatabase(second), world_schema::SetupError);
	EXPECT_EQ(version, secondVersion());
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = '{}' AND `TABLE_NAME` IN ('after_refused', 'of_next_version')", SECOND)));

	// After its owner corrects it, the next start runs both.
	writeMigration(version + 1, { "UPDATE `players` SET `level` = 9 WHERE `account_id` IN (SELECT `id` FROM `accounts`)", "CREATE TABLE `after_refused` (`id` INT NOT NULL)" });
	EXPECT_NO_THROW(DatabaseManager::updateDatabase(second));
	EXPECT_EQ(version + 2, secondVersion());
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `{}`.`players` WHERE `level` <> 9", SECOND)));
}

TEST_F(WorldMigrationsDBTest, NoMigrationRunsAfterOneThatFailed) {
	const auto version = mainVersion();
	for (const auto* broken : {
			 "function onUpdateDatabase() error('the reason') end",
			 "function onUpdateDatabase() error() end",
			 "this is not Lua",
			 "local thereIsNoFunction = 1",
		 }) {
		run(fmt::format("DROP TABLE IF EXISTS `{}`.`of_next_version`", SECOND));
		run(fmt::format("UPDATE `{}`.`server_config` SET `value` = '{}' WHERE `config` = 'db_version'", SECOND, version));
		writeMigration(version + 1, {});
		writeScript(version + 2, broken);
		writeMigration(version + 3, { "CREATE TABLE `of_next_version` (`id` INT NOT NULL)" });

		EXPECT_NO_THROW(DatabaseManager::updateDatabase(second)) << broken;
		EXPECT_EQ(version + 1, secondVersion()) << broken;
		EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = '{}' AND `TABLE_NAME` = 'of_next_version'", SECOND))) << broken;

		// After its owner corrects it, the next start runs both.
		writeMigration(version + 2, {});
		EXPECT_NO_THROW(DatabaseManager::updateDatabase(second)) << broken;
		EXPECT_EQ(version + 3, secondVersion()) << broken;
	}
}

TEST_F(WorldMigrationsDBTest, AChangeOfTheAccountsBelongsToTheMainWorld) {
	const auto version = mainVersion();
	writeMigration(version + 1, { "ALTER TABLE `accounts` ADD COLUMN `of_migration` INT NOT NULL DEFAULT 0" });
	EXPECT_NO_THROW(DatabaseManager::updateDatabase(second));
	EXPECT_EQ(version + 1, secondVersion());
	EXPECT_EQ(0, number(fmt::format("SELECT COUNT(*) FROM `information_schema`.`COLUMNS` WHERE `TABLE_SCHEMA` = '{}' AND `COLUMN_NAME` = 'of_migration'", MAIN)));
}
