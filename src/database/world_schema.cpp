/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "database/world_schema.hpp"

#include "config/configmanager.hpp"
#include "database/database.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <cctype>
	#include <stdexcept>
	#include <vector>
	#include <fmt/format.h>
#endif

namespace {
	// The order is the one in which they can be dropped: `accounts` is referenced by the others.
	constexpr std::array<std::string_view, 8> SHARED_TABLES {
		"account_ban_history",
		"account_bans",
		"account_sessions",
		"account_vipgroups",
		"coins_transactions",
		"ip_bans",
		"store_history",
		"accounts",
	};

	struct ForeignKey {
		std::string table;
		std::string name;
		std::string columns;
		std::string referencedTable;
		std::string referencedColumns;
		std::string onDelete;
		std::string onUpdate;
	};

	std::string lowered(std::string_view text) {
		std::string result { text };
		std::ranges::transform(result, result.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
		return result;
	}

	bool isWordCharacter(char character) {
		return std::isalnum(static_cast<unsigned char>(character)) != 0 || character == '_' || character == '$' || character == '-';
	}

	// The first words of a statement, without comments. The rest of it can be a large blob and is not needed.
	std::vector<std::string> firstWords(std::string_view sql, size_t limit) {
		std::vector<std::string> words;
		size_t position = 0;
		while (position < sql.size() && words.size() < limit) {
			const auto rest = sql.substr(position);
			if (rest.starts_with("/*")) {
				const auto end = sql.find("*/", position + 2);
				position = end == std::string_view::npos ? sql.size() : end + 2;
			} else if (rest.starts_with('#') || rest.starts_with("--")) {
				const auto end = sql.find('\n', position);
				position = end == std::string_view::npos ? sql.size() : end + 1;
			} else if (rest.starts_with('`')) {
				const auto end = sql.find('`', position + 1);
				if (end == std::string_view::npos) {
					break;
				}
				words.emplace_back(sql.substr(position + 1, end - position - 1));
				position = end + 1;
			} else if (isWordCharacter(rest.front())) {
				const auto length = static_cast<size_t>(std::ranges::find_if_not(rest, isWordCharacter) - rest.begin());
				words.emplace_back(rest.substr(0, length));
				position += length;
			} else {
				if (rest.front() == '.') {
					words.emplace_back(".");
				}
				++position;
			}
		}
		return words;
	}

	void execute(const std::string &statement) {
		if (!Database::getInstance().executeQuery(statement)) {
			throw std::runtime_error("The database refused a statement of the multiworld setup. The error is above. Check that the database user has all privileges on both databases.");
		}
	}

	std::string literal(std::string_view text) {
		return Database::getInstance().escapeString(std::string { text });
	}

	int64_t count(const std::string &from) {
		const auto result = Database::getInstance().storeQuery(fmt::format("SELECT COUNT(*) AS `total` FROM {}", from));
		if (!result) {
			throw std::runtime_error("The database could not be read during the multiworld setup. The error is above.");
		}
		return result->getNumber<int64_t>("total");
	}

	std::vector<std::string_view> ownedSharedTables(const std::string &database) {
		std::vector<std::string_view> tables;
		std::ranges::copy_if(SHARED_TABLES, std::back_inserter(tables), [&](const auto &table) {
			return count(fmt::format("`information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = {} AND `TABLE_NAME` = {} AND `TABLE_TYPE` = 'BASE TABLE'", literal(database), literal(table))) > 0;
		});
		return tables;
	}

	std::vector<ForeignKey> foreignKeys(const std::string &database) {
		bool succeeded = false;
		const auto result = Database::getInstance().storeQuery(fmt::format("SELECT k.`TABLE_NAME` AS `table`, k.`CONSTRAINT_NAME` AS `name`, k.`REFERENCED_TABLE_NAME` AS `referenced`, "
		                                                                   "GROUP_CONCAT(CONCAT('`', k.`COLUMN_NAME`, '`') ORDER BY k.`ORDINAL_POSITION`) AS `columns`, "
		                                                                   "GROUP_CONCAT(CONCAT('`', k.`REFERENCED_COLUMN_NAME`, '`') ORDER BY k.`ORDINAL_POSITION`) AS `referenced_columns`, "
		                                                                   "MAX(r.`DELETE_RULE`) AS `on_delete`, MAX(r.`UPDATE_RULE`) AS `on_update` "
		                                                                   "FROM `information_schema`.`KEY_COLUMN_USAGE` k JOIN `information_schema`.`REFERENTIAL_CONSTRAINTS` r "
		                                                                   "ON r.`CONSTRAINT_SCHEMA` = k.`CONSTRAINT_SCHEMA` AND r.`TABLE_NAME` = k.`TABLE_NAME` AND r.`CONSTRAINT_NAME` = k.`CONSTRAINT_NAME` "
		                                                                   "WHERE k.`TABLE_SCHEMA` = {0} AND k.`REFERENCED_TABLE_SCHEMA` = {0} "
		                                                                   "GROUP BY k.`TABLE_NAME`, k.`CONSTRAINT_NAME`, k.`REFERENCED_TABLE_NAME`",
		                                                                   literal(database)),
		                                                       succeeded);
		if (!succeeded) {
			throw std::runtime_error("The foreign keys could not be read during the multiworld setup. The error is above.");
		}

		std::vector<ForeignKey> keys;
		if (!result) {
			return keys;
		}
		do {
			keys.push_back({ result->getString("table"), result->getString("name"), result->getString("columns"), result->getString("referenced"), result->getString("referenced_columns"), result->getString("on_delete"), result->getString("on_update") });
		} while (result->next());
		return keys;
	}

	void requireMainWorld(const world_schema::World &world, int32_t latestMigration) {
		const auto result = Database::getInstance().storeQuery(fmt::format("SELECT `value` FROM `{}`.`server_config` WHERE `config` = 'db_version'", world.accountsDatabase));
		if (!result) {
			throw std::runtime_error(fmt::format("Cannot read the main world in the database '{}' (accountsDatabase in config.lua).", world.accountsDatabase));
		}

		const auto version = result->getNumber<int32_t>("value");
		if (version < latestMigration) {
			throw std::runtime_error(fmt::format("The main world is at database version {} and this server needs {}. Start the main world with this version of the server first.", version, latestMigration));
		}

		if (ownedSharedTables(world.accountsDatabase).size() != SHARED_TABLES.size()) {
			throw std::runtime_error(fmt::format("The database '{}' does not have its own accounts. accountsDatabase in config.lua must name the database of the main world.", world.accountsDatabase));
		}
	}

	void requireFreeWorldId(const world_schema::World &world) {
		const auto result = Database::getInstance().storeQuery(fmt::format("SELECT `config`, `value` FROM `{}`.`server_config` WHERE `config` LIKE 'world\\_schema:%'", world.accountsDatabase));
		if (!result) {
			return;
		}
		const auto key = fmt::format("world_schema:{}", world.id);
		do {
			const auto registeredKey = result->getString("config");
			const auto registeredDatabase = result->getString("value");
			if ((registeredKey == key) != (registeredDatabase == world.database)) {
				throw std::runtime_error(fmt::format("The main world already knows the database '{}' as '{}'. Use another worldId in config.lua, or the one of this database.", registeredDatabase, registeredKey));
			}
		} while (result->next());
	}

	// The account tables are dropped, so only a database that was just created with schema.sql is accepted.
	void requireNewDatabase(const world_schema::World &world, const std::vector<std::string_view> &owned) {
		const auto hasAccounts = std::ranges::find(owned, "accounts") != owned.end() && count(fmt::format("`{}`.`accounts`", world.database)) > 1;
		if (hasAccounts || count(fmt::format("`{}`.`players` WHERE `lastlogin` <> 0", world.database)) > 0) {
			throw std::runtime_error(fmt::format("The database '{}' already has its own accounts or characters that were played, and would lose them. Create a new database with schema.sql for the additional world.", world.database));
		}
	}

	void convertNewDatabase(const world_schema::World &world, const std::vector<std::string_view> &owned) {
		const auto &main = world.accountsDatabase;
		const auto firstPlayerId = static_cast<uint32_t>(world.id) * world_schema::PLAYER_IDS_PER_WORLD;

		// A character of schema.sql stays only when the same account has it in the main world. Otherwise the account with that
		// id can be of a player, who would receive the GOD.
		execute(fmt::format("DELETE FROM `{0}`.`players` WHERE NOT EXISTS (SELECT 1 FROM `{1}`.`players` m WHERE m.`account_id` = `{0}`.`players`.`account_id` AND m.`name` = `{0}`.`players`.`name` AND m.`group_id` = `{0}`.`players`.`group_id`)", world.database, main));
		execute(fmt::format("UPDATE `{}`.`players` SET `id` = `id` + {} WHERE `id` <= {}", world.database, firstPlayerId, firstPlayerId));
		execute(fmt::format("ALTER TABLE `{}`.`players` AUTO_INCREMENT = {}", world.database, firstPlayerId + 1));

		for (const auto &key : foreignKeys(world.database)) {
			if (world_schema::isSharedTable(key.table) || !world_schema::isSharedTable(key.referencedTable)) {
				continue;
			}
			execute(fmt::format("ALTER TABLE `{}`.`{}` DROP FOREIGN KEY `{}`, ADD FOREIGN KEY ({}) REFERENCES `{}`.`{}` ({}) ON DELETE {} ON UPDATE {}", world.database, key.table, key.name, key.columns, main, key.referencedTable, key.referencedColumns, key.onDelete, key.onUpdate));
		}

		for (const auto &table : owned) {
			execute(fmt::format("DROP TABLE `{}`.`{}`", world.database, table));
		}
	}

	// A character of any world can ban an account, so a shared table cannot require that the character is in the main world.
	void releaseSharedTables(const world_schema::World &world) {
		for (const auto &key : foreignKeys(world.accountsDatabase)) {
			if (world_schema::isSharedTable(key.table) && !world_schema::isSharedTable(key.referencedTable)) {
				execute(fmt::format("ALTER TABLE `{}`.`{}` DROP FOREIGN KEY `{}`", world.accountsDatabase, key.table, key.name));
			}
		}
	}
}

namespace world_schema {
	bool isSharedTable(std::string_view table) {
		return std::ranges::find(SHARED_TABLES, lowered(table)) != SHARED_TABLES.end();
	}

	std::string changedTable(std::string_view statement) {
		const auto words = firstWords(statement, 24);
		if (words.empty()) {
			return {};
		}

		const auto verb = lowered(words.front());
		constexpr std::array<std::string_view, 8> verbs { "insert", "replace", "update", "delete", "truncate", "alter", "create", "drop" };
		if (std::ranges::find(verbs, verb) == verbs.end()) {
			return {};
		}

		// The table of these comes after a word in the middle: DELETE a FROM accounts a, CREATE INDEX name ON accounts.
		size_t position = 1;
		const auto skipTo = [&](std::string_view word) {
			while (position < words.size() && lowered(words[position]) != word) {
				++position;
			}
			++position;
		};
		if (verb == "delete") {
			skipTo("from");
		} else if (verb == "create" || verb == "drop") {
			const auto kind = std::ranges::find_if(words, [](const auto &word) {
				const auto name = lowered(word);
				return name == "table" || name == "index" || name == "trigger" || name == "view" || name == "procedure" || name == "function" || name == "event";
			});
			const auto name = kind == words.end() ? std::string {} : lowered(*kind);
			if (name == "index" || (name == "trigger" && verb == "create")) {
				skipTo("on");
			} else if (name != "table") {
				return {};
			}
		}

		constexpr std::array<std::string_view, 13> options { "low_priority", "delayed", "high_priority", "quick", "ignore", "into", "table", "temporary", "online", "if", "not", "exists", "or" };
		while (position < words.size() && std::ranges::find(options, lowered(words[position])) != options.end()) {
			++position;
		}
		if (position + 2 < words.size() && words[position + 1] == ".") {
			position += 2;
		}
		return position < words.size() ? words[position] : std::string {};
	}

	std::string configurationError(const World &world) {
		const auto validName = [](const std::string &name) {
			return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, isWordCharacter);
		};
		if (!validName(world.accountsDatabase) || !validName(world.database)) {
			return "accountsDatabase and mysqlDatabase can only have letters, numbers, '_', '$' and '-'.";
		}
		if (lowered(world.accountsDatabase) == lowered(world.database)) {
			return "accountsDatabase must name the database of the main world, and mysqlDatabase the one of this world. On the main world, leave accountsDatabase empty.";
		}
		if (world.id < 1 || world.id > MAX_WORLD_ID) {
			return fmt::format("worldId must be from 1 to {} when accountsDatabase is set.", MAX_WORLD_ID);
		}
		return {};
	}

	bool isAdditionalWorld() {
		return !g_configManager().getString(ACCOUNTS_DATABASE).empty();
	}

	World configuredWorld() {
		return { g_configManager().getString(MYSQL_DB), g_configManager().getString(ACCOUNTS_DATABASE), g_configManager().getNumber(WORLD_ID) };
	}

	void prepare(const World &world, int32_t latestMigration) {
		if (const auto error = configurationError(world); !error.empty()) {
			throw std::runtime_error(error);
		}
		requireMainWorld(world, latestMigration);
		requireFreeWorldId(world);

		if (const auto owned = ownedSharedTables(world.database); !owned.empty()) {
			requireNewDatabase(world, owned);
			g_logger().info("Preparing the database '{}' as world {} of '{}'...", world.database, world.id, world.accountsDatabase);
			convertNewDatabase(world, owned);
		}
		refreshViews(world);
		releaseSharedTables(world);
		execute(fmt::format("INSERT IGNORE INTO `{}`.`server_config` (`config`, `value`) VALUES ('world_schema:{}', {})", world.accountsDatabase, world.id, literal(world.database)));
	}

	void refreshViews(const World &world) {
		for (const auto &table : SHARED_TABLES) {
			execute(fmt::format("CREATE OR REPLACE SQL SECURITY INVOKER VIEW `{0}`.`{2}` AS SELECT * FROM `{1}`.`{2}`", world.database, world.accountsDatabase, table));
		}
	}
}
