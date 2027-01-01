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
	#include <cstdlib>
	#include <regex>
	#include <vector>
	#include <fmt/format.h>
#endif

namespace {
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
				if (rest.front() == '.' || rest.front() == ',') {
					words.emplace_back(rest.substr(0, 1));
				}
				++position;
			}
		}
		return words;
	}

	void execute(const std::string &statement) {
		if (!Database::getInstance().executeQuery(statement)) {
			throw world_schema::SetupError("The database refused a statement of the multiworld setup. The error is above. Check that the database user has all privileges on both databases.");
		}
	}

	std::string literal(std::string_view text) {
		return Database::getInstance().escapeString(std::string { text });
	}

	// The rows of the query, each one as the values of the columns in this order.
	std::vector<std::vector<std::string>> readRows(const std::string &query, const std::vector<std::string> &columns) {
		bool succeeded = false;
		const auto result = Database::getInstance().storeQuery(query, succeeded);
		if (!succeeded) {
			throw world_schema::SetupError("The database could not be read during the multiworld setup. The error is above.");
		}

		std::vector<std::vector<std::string>> rows;
		if (result) {
			do {
				auto &row = rows.emplace_back();
				std::ranges::transform(columns, std::back_inserter(row), [&](const auto &column) { return result->getString(column); });
			} while (result->next());
		}
		return rows;
	}

	std::vector<std::string> ownTables(const std::string &database) {
		std::vector<std::string> tables;
		for (auto &row : readRows(fmt::format("SELECT `TABLE_NAME` AS `name` FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = {} AND `TABLE_TYPE` = 'BASE TABLE' ORDER BY `TABLE_NAME`", literal(database)), { "name" })) {
			tables.push_back(std::move(row.front()));
		}
		return tables;
	}

	// Also without views, because the setup would replace one that has the name of a shared table.
	bool isEmptyDatabase(const std::string &database) {
		return readRows(fmt::format("SELECT `TABLE_NAME` AS `name` FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = {} LIMIT 1", literal(database)), { "name" }).empty();
	}

	// The worlds that the main one knows, as the pairs of its server_config.
	std::vector<std::vector<std::string>> registeredWorlds(const world_schema::World &world) {
		return readRows(fmt::format("SELECT `config`, `value` FROM `{}`.`server_config` WHERE `config` LIKE 'world\\_schema:%'", world.accountsDatabase), { "config", "value" });
	}

	std::string registryKey(const world_schema::World &world) {
		return fmt::format("world_schema:{}", world.id);
	}

	bool isRegistered(const world_schema::World &world) {
		bool registered = false;
		for (const auto &row : registeredWorlds(world)) {
			if ((row[0] == registryKey(world)) != (row[1] == world.database)) {
				throw world_schema::SetupError(fmt::format("The main world already knows the database '{}' as '{}'. Use another worldId in config.lua, or the one of this database.", row[1], row[0]));
			}
			registered = registered || row[0] == registryKey(world);
		}
		return registered;
	}

	void requireMainWorld(const world_schema::World &world) {
		const auto tables = ownTables(world.accountsDatabase);
		const auto isMain = std::ranges::all_of(SHARED_TABLES, [&](const auto &table) { return std::ranges::find(tables, table) != tables.end(); });
		if (!isMain) {
			throw world_schema::SetupError(fmt::format("The database '{}' does not have its own accounts. accountsDatabase in config.lua must name the database of the main world, which was already started.", world.accountsDatabase));
		}
	}

	// The main world runs a migration before the others.
	void requireMainVersion(const world_schema::World &world, int32_t version) {
		const auto rows = readRows(fmt::format("SELECT `value` FROM `{}`.`server_config` WHERE `config` = 'db_version'", world.accountsDatabase), { "value" });
		const auto mainVersion = rows.empty() ? std::string { "0" } : rows[0][0];
		if (std::atoi(mainVersion.c_str()) < version) {
			throw world_schema::SetupError(fmt::format("The main world is at database version {} and this server needs {}. Start the main world with this version of the server first.", mainVersion, version));
		}
	}

	// An imported database can have ids of any size. A repeated one would mix two characters in the shared tables.
	void requireFreeIds(const world_schema::World &world) {
		const auto first = static_cast<uint32_t>(world.id) * world_schema::PLAYER_IDS_PER_WORLD + 1;
		const auto last = first + world_schema::PLAYER_IDS_PER_WORLD - 1;
		// With the id just before them, the next character of the main world would have the first one.
		if (!readRows(fmt::format("SELECT `id` FROM `{}`.`players` WHERE `id` BETWEEN {} AND {} LIMIT 1", world.accountsDatabase, first - 1, last), { "id" }).empty()) {
			throw world_schema::SetupError(fmt::format("The main world already has characters with ids from {} to {}, so the ones of worldId {} are not free. Use another worldId in config.lua.", first - 1, last, world.id));
		}

		// A deleted character still leaves the next id after its own, so the main world would go on with the ids of this one.
		const auto create = readRows(fmt::format("SHOW CREATE TABLE `{}`.`players`", world.accountsDatabase), { "Create Table" }).at(0)[0];
		std::smatch next;
		if (std::regex_search(create, next, std::regex(R"(\) ENGINE=\w+ AUTO_INCREMENT=(\d+))")) && std::stoull(next[1]) >= first && std::stoull(next[1]) <= last) {
			// The database uses the id after the highest one that exists.
			execute(fmt::format("ALTER TABLE `{}`.`players` AUTO_INCREMENT = 1", world.accountsDatabase));
		}
	}

	// MySQL 8 with its default settings refuses the triggers of a user that is not an administrator. Knowing it before
	// anything is created keeps the database empty, so the next start can try again.
	void requireTriggers(const world_schema::World &world) {
		execute(fmt::format("CREATE TABLE `{}`.`world_setup_check` (`id` INT)", world.database));
		const auto allowed = g_database().executeQuery(fmt::format("CREATE TRIGGER `{0}`.`world_setup_check` AFTER INSERT ON `{0}`.`world_setup_check` FOR EACH ROW SET @canary_setup_check = 1", world.database));
		execute(fmt::format("DROP TABLE `{}`.`world_setup_check`", world.database));
		if (!allowed) {
			throw world_schema::SetupError("The database user cannot create triggers, which a new world needs. The error is above. If it names log_bin_trust_function_creators, run this as the administrator of the database and start again: SET PERSIST log_bin_trust_function_creators = 1; (MariaDB: SET GLOBAL).");
		}
	}

	// The tables of the main world without their rows, also with the columns and tables that a website added.
	void createTables(const world_schema::World &world) {
		// tableOfWorld reads the names between backticks, whatever the settings of the database server are.
		execute("SET @canary_sql_mode = @@SESSION.sql_mode");
		execute("SET SESSION sql_mode = 'NO_ENGINE_SUBSTITUTION'");
		execute("SET SESSION sql_quote_show_create = 1");
		// The tables reference each other, so no order works for all of them.
		execute("SET SESSION foreign_key_checks = 0");
		for (const auto &table : ownTables(world.accountsDatabase)) {
			if (world_schema::isSharedTable(table)) {
				continue;
			}
			const auto rows = readRows(fmt::format("SHOW CREATE TABLE `{}`.`{}`", world.accountsDatabase, table), { "Create Table" });
			execute(world_schema::tableOfWorld(rows.at(0)[0], table, world));
		}
		execute("SET SESSION foreign_key_checks = 1");
		execute("SET SESSION sql_mode = @canary_sql_mode");
		execute(fmt::format("ALTER TABLE `{}`.`players` AUTO_INCREMENT = {}", world.database, static_cast<uint32_t>(world.id) * world_schema::PLAYER_IDS_PER_WORLD + 1));
	}

	void createFirstRows(const world_schema::World &world) {
		const auto copy = [&](std::string_view table, std::string_view condition) {
			execute(fmt::format("INSERT INTO `{0}`.`{2}` SELECT * FROM `{1}`.`{2}` WHERE {3}", world.database, world.accountsDatabase, table, condition));
		};
		copy("server_config", "`config` = 'db_version'");
		execute(fmt::format("INSERT INTO `{}`.`server_config` (`config`, `value`) VALUES ('motd_hash', ''), ('motd_num', '0'), ('players_record', '0')", world.database));
		copy("boosted_boss", "1");
		copy("boosted_creature", "1");
		// It says that the old tables were already read, which is true for a new world.
		copy("kv_store", "`key_name` = 'cyclopedia.atomic.migration-v1'");
		// No donations yet. The same first value as in schema.sql, because the one of the main world has its totals.
		execute(fmt::format("INSERT INTO `{}`.`kv_store` (`key_name`, `timestamp`, `value`) VALUES ('cyclopedia.atomic.donations', UNIX_TIMESTAMP() * 1000, 0x0a257b2276657273696f6e223a312c226c6173745f646179223a302c226172656173223a7b7d7d)", world.database));

		// The gods can enter the new world before a website creates characters in it. Everything else in them is new.
		constexpr auto columns = "`name`, `group_id`, `account_id`, `level`, `vocation`, `health`, `healthmax`, `experience`, `looktype`, `lookhead`, `lookbody`, `looklegs`, `lookfeet`, `mana`, `manamax`, `town_id`, `cap`, `sex`";
		execute(fmt::format("INSERT INTO `{0}`.`players` ({2}, `conditions`) SELECT {2}, '' FROM `{1}`.`players` WHERE `group_id` = 6 AND `deletion` = 0", world.database, world.accountsDatabase, columns));
	}

	// After the first rows: they are copies, and the triggers are for what the game and the website create.
	void createTriggers(const world_schema::World &world) {
		const auto triggers = readRows(fmt::format("SELECT `TRIGGER_NAME` AS `name`, `EVENT_OBJECT_TABLE` AS `table`, `ACTION_TIMING` AS `time`, `EVENT_MANIPULATION` AS `event`, `ACTION_STATEMENT` AS `body` FROM `information_schema`.`TRIGGERS` WHERE `TRIGGER_SCHEMA` = {}", literal(world.accountsDatabase)), { "name", "table", "time", "event", "body" });
		for (const auto &trigger : triggers) {
			if (!world_schema::isSharedTable(trigger[1])) {
				execute(fmt::format("CREATE TRIGGER `{0}`.`{1}` {2} {3} ON `{0}`.`{4}` FOR EACH ROW {5}", world.database, trigger[0], trigger[2], trigger[3], trigger[1], trigger[4]));
			}
		}
	}

	// A character of any world can ban an account, so a shared table cannot require that the character is in the main world.
	void releaseSharedTables(const world_schema::World &world) {
		const auto keys = readRows(fmt::format("SELECT `TABLE_NAME` AS `table`, `CONSTRAINT_NAME` AS `name`, `REFERENCED_TABLE_NAME` AS `referenced` FROM `information_schema`.`REFERENTIAL_CONSTRAINTS` WHERE `CONSTRAINT_SCHEMA` = {}", literal(world.accountsDatabase)), { "table", "name", "referenced" });
		for (const auto &key : keys) {
			if (world_schema::isSharedTable(key[0]) && !world_schema::isSharedTable(key[2])) {
				execute(fmt::format("ALTER TABLE `{}`.`{}` DROP FOREIGN KEY `{}`", world.accountsDatabase, key[0], key[1]));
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

	bool mixesSharedTables(std::string_view statement) {
		const auto first = firstWords(statement, 1);
		const auto verb = first.empty() ? std::string {} : lowered(first.front());
		if (verb != "update" && verb != "delete" && verb != "drop" && verb != "rename" && verb != "with") {
			return false;
		}

		// The tables come before the new values or the condition, which can read any table.
		const auto words = firstWords(statement, statement.size());
		const auto end = std::ranges::find_if(words, [&](const auto &word) {
			const auto name = lowered(word);
			return (verb == "update" && name == "set") || (verb == "delete" && (name == "where" || name == "order"));
		});
		const auto tables = std::ranges::subrange(words.begin(), end);
		if (std::ranges::none_of(tables, isSharedTable)) {
			return false;
		}
		return verb == "with" || verb == "rename" || std::ranges::any_of(tables, [](const auto &word) {
				   const auto name = lowered(word);
				   return name == "," || name == "join" || name == "straight_join" || name == "using";
			   });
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

	std::string tableOfWorld(std::string create, std::string_view table, const World &world) {
		// Only these two parts of the answer of SHOW CREATE TABLE name the table or the next id.
		const auto name = fmt::format("CREATE TABLE `{}`", table);
		if (create.starts_with(name)) {
			create.replace(0, name.size(), fmt::format("CREATE TABLE `{}`.`{}`", world.database, table));
		}
		create = std::regex_replace(create, std::regex(R"(\) ENGINE=(\w+) AUTO_INCREMENT=\d+)"), ") ENGINE=$1");
		for (const auto &shared : SHARED_TABLES) {
			// With the columns, or a main database named after a table would match again.
			const auto reference = fmt::format("REFERENCES `{}` (", shared);
			const auto ofMain = fmt::format("REFERENCES `{}`.`{}` (", world.accountsDatabase, shared);
			auto position = create.find(reference);
			while (position != std::string::npos) {
				create.replace(position, reference.size(), ofMain);
				position = create.find(reference, position + ofMain.size());
			}
		}
		return create;
	}

	void prepare(const World &world, int32_t version) {
		if (const auto error = configurationError(world); !error.empty()) {
			throw world_schema::SetupError(error);
		}
		requireMainWorld(world);
		requireMainVersion(world, version);
		if (isRegistered(world)) {
			if (ownTables(world.database).empty()) {
				throw SetupError(fmt::format("The main world knows the database '{0}', but it has no tables. Restore its backup. To create the world again, first delete the row '{1}' of `{2}`.`server_config`.", world.database, registryKey(world), world.accountsDatabase));
			}
			refreshViews(world);
			return;
		}

		if (!isEmptyDatabase(world.database)) {
			throw world_schema::SetupError(fmt::format("The database '{}' is not empty and is not a world of '{}'. Create an empty database for the additional world, without schema.sql. If a first start of this world failed, delete its database and create it again.", world.database, world.accountsDatabase));
		}
		requireFreeIds(world);
		requireTriggers(world);
		g_logger().info("Creating world {} of '{}' in the database '{}'...", world.id, world.accountsDatabase, world.database);
		createTables(world);
		refreshViews(world);
		createFirstRows(world);
		createTriggers(world);
		releaseSharedTables(world);
		// The last step, so a world that was not created to the end is never used.
		execute(fmt::format("INSERT INTO `{}`.`server_config` (`config`, `value`) VALUES ('{}', {})", world.accountsDatabase, registryKey(world), literal(world.database)));
	}

	void refreshViews(const World &world) {
		for (const auto &table : SHARED_TABLES) {
			execute(fmt::format("CREATE OR REPLACE SQL SECURITY INVOKER VIEW `{0}`.`{2}` AS SELECT * FROM `{1}`.`{2}`", world.database, world.accountsDatabase, table));
		}
	}
}
