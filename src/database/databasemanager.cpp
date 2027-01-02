/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "database/databasemanager.hpp"

#include "config/configmanager.hpp"
#include "database/world_schema.hpp"
#include "lua/functions/core/libs/core_libs_functions.hpp"
#include "lua/scripts/luascript.hpp"

namespace InternalDBManager {
	int32_t extractVersionFromFilename(const std::string &filename) {
		std::regex versionRegex(R"((\d+)\.lua)");
		std::smatch match;

		if (std::regex_search(filename, match, versionRegex) && match.size() > 1) {
			return std::stoi(match.str(1));
		}

		return -1;
	}

	// db.query in the migrations of an additional world. The main world already ran the same migration, so a statement that
	// changes a table of the accounts must not run a second time. The upvalue receives the statement that cannot run here.
	int queryOwnTables(lua_State* L) {
		auto &refused = *static_cast<std::string*>(lua_touserdata(L, lua_upvalueindex(1)));
		if (!refused.empty()) {
			// The rest could remove what the corrected statement needs.
			Lua::pushBoolean(L, false);
			return 1;
		}
		const auto statement = Lua::getString(L, -1);
		if (world_schema::mixesSharedTables(statement)) {
			refused = statement;
			Lua::pushBoolean(L, false);
			return 1;
		}
		if (const auto table = world_schema::changedTable(statement); world_schema::isSharedTable(table)) {
			g_logger().debug("[{}] The change of the table {} belongs to the main world", __FUNCTION__, table);
			Lua::pushBoolean(L, true);
			return 1;
		}
		Lua::pushBoolean(L, Database::getInstance().executeQuery(statement));
		return 1;
	}
}

bool DatabaseManager::optimizeTables() {
	Database &db = Database::getInstance();
	std::ostringstream query;

	query << "SELECT `TABLE_NAME` FROM `information_schema`.`TABLES` WHERE `TABLE_SCHEMA` = " << db.escapeString(g_configManager().getString(MYSQL_DB)) << " AND `DATA_FREE` > 0";
	DBResult_ptr result = db.storeQuery(query.str());
	if (!result) {
		return false;
	}

	do {
		std::string tableName = result->getString("TABLE_NAME");

		query.str(std::string());
		query << "OPTIMIZE TABLE `" << tableName << '`';

		std::string tableResult;
		if (db.executeQuery(query.str())) {
			tableResult = "[Success]";
		} else {
			tableResult = "[Failed]";
		}

		g_logger().info("Optimizing table {}... {}", tableName, tableResult);
	} while (result->next());

	return true;
}

bool DatabaseManager::tableExists(const std::string &tableName) {
	Database &db = Database::getInstance();

	std::ostringstream query;
	query << "SELECT `TABLE_NAME` FROM `information_schema`.`tables` WHERE `TABLE_SCHEMA` = " << db.escapeString(g_configManager().getString(MYSQL_DB)) << " AND `TABLE_NAME` = " << db.escapeString(tableName) << " LIMIT 1";
	return db.storeQuery(query.str()).get() != nullptr;
}

bool DatabaseManager::isDatabaseSetup() {
	Database &db = Database::getInstance();
	std::ostringstream query;
	query << "SELECT `TABLE_NAME` FROM `information_schema`.`tables` WHERE `TABLE_SCHEMA` = " << db.escapeString(g_configManager().getString(MYSQL_DB));
	return db.storeQuery(query.str()).get() != nullptr;
}

int32_t DatabaseManager::getDatabaseVersion() {
	if (!tableExists("server_config")) {
		Database &db = Database::getInstance();
		db.executeQuery("CREATE TABLE `server_config` (`config` VARCHAR(50) NOT NULL, `value` VARCHAR(256) NOT NULL DEFAULT '', UNIQUE(`config`)) ENGINE = InnoDB");
		db.executeQuery("INSERT INTO `server_config` VALUES ('db_version', 0)");
		return 0;
	}

	int32_t version = 0;
	if (getDatabaseConfig("db_version", version)) {
		return version;
	}
	return -1;
}

namespace {
	// Version and file of each migration, from the oldest to the newest.
	std::vector<std::pair<int32_t, std::string>> readMigrations() {
		std::vector<std::pair<int32_t, std::string>> migrations;
		for (const auto &entry : std::filesystem::directory_iterator(g_configManager().getString(DATA_DIRECTORY) + "/migrations/")) {
			if (entry.is_regular_file()) {
				migrations.emplace_back(InternalDBManager::extractVersionFromFilename(entry.path().filename().string()), entry.path().string());
			}
		}
		std::ranges::sort(migrations);
		return migrations;
	}
}

int32_t DatabaseManager::getLatestVersion() {
	const auto migrations = readMigrations();
	return migrations.empty() ? 0 : migrations.back().first;
}

void DatabaseManager::updateDatabase(const world_schema::World &world) {
	Benchmark bm;
	lua_State* L = luaL_newstate();
	if (!L) {
		return;
	}

	luaL_openlibs(L);
	CoreLibsFunctions::init(L);

	int32_t currentVersion = getDatabaseVersion();
	const auto migrations = readMigrations();

	const bool isAdditionalWorld = !world.accountsDatabase.empty();
	std::string refused;
	if (isAdditionalWorld) {
		// Not registerMethod: the documentation of the Lua API would take this one for the db.query of the scripts.
		lua_getglobal(L, "db");
		lua_pushlightuserdata(L, &refused);
		lua_pushcclosure(L, InternalDBManager::queryOwnTables, 1);
		lua_setfield(L, -2, "query");
		lua_pop(L, 1);
	}

	for (const auto &[fileVersion, scriptPath] : migrations) {
		if (fileVersion > currentVersion) {
			if (!LuaScriptInterface::reserveScriptEnv()) {
				break;
			}

			// Without this, a file that does not have the function would run the one of the migration before it.
			lua_pushnil(L);
			lua_setglobal(L, "onUpdateDatabase");

			bool failed = luaL_dofile(L, scriptPath.c_str()) != 0;
			if (!failed) {
				lua_getglobal(L, "onUpdateDatabase");
				failed = lua_pcall(L, 0, 1, 0) != 0;
			}
			if (!refused.empty()) {
				// Neither this version nor a newer one can be recorded, or the change would never reach this world.
				LuaScriptInterface::resetScriptEnv();
				lua_close(L);
				throw world_schema::SetupError(fmt::format("The migration {} cannot run in an additional world, because this statement uses a table of the accounts together with others. Change one table in each statement and read the others in a subquery: {}", fileVersion, refused));
			}
			if (failed) {
				LuaScriptInterface::resetScriptEnv();
				// A newer version cannot be recorded, or this migration would never run again.
				const auto* reason = lua_tostring(L, -1);
				g_logger().error("[DatabaseManager::updateDatabase - Version: {}] {}", fileVersion, reason ? reason : "unknown error");
				g_logger().error("The database stays in version {}. The migration {} and the newer ones run again in the next start", currentVersion, fileVersion);
				break;
			}

			currentVersion = fileVersion;
			g_logger().info("Database has been updated to version {}", currentVersion);
			registerDatabaseConfig("db_version", currentVersion);

			LuaScriptInterface::resetScriptEnv();
		}
	}

	double duration = bm.duration();
	if (duration < 1000.0) {
		g_logger().debug("Database update completed in {:.2f} ms", duration);
	} else {
		g_logger().debug("Database update completed in {:.2f} seconds", duration / 1000.0);
	}
	lua_close(L);

	if (isAdditionalWorld) {
		world_schema::refreshViews(world);
	}
}

bool DatabaseManager::getDatabaseConfig(const std::string &config, int32_t &value) {
	Database &db = Database::getInstance();
	std::ostringstream query;
	query << "SELECT `value` FROM `server_config` WHERE `config` = " << db.escapeString(config);

	DBResult_ptr result = db.storeQuery(query.str());
	if (!result) {
		return false;
	}

	value = result->getNumber<int32_t>("value");
	return true;
}

void DatabaseManager::registerDatabaseConfig(const std::string &config, int32_t value) {
	Database &db = Database::getInstance();
	std::ostringstream query;

	int32_t tmp;

	if (!getDatabaseConfig(config, tmp)) {
		query << "INSERT INTO `server_config` VALUES (" << db.escapeString(config) << ", '" << value << "')";
	} else {
		query << "UPDATE `server_config` SET `value` = '" << value << "' WHERE `config` = " << db.escapeString(config);
	}

	db.executeQuery(query.str());
}
