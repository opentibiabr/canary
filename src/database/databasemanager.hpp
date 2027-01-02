/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "database/database.hpp"

namespace world_schema {
	struct World;
}

class DatabaseManager {
public:
	static bool tableExists(const std::string &table);

	static int32_t getDatabaseVersion();
	// The version of the newest migration of this server.
	static int32_t getLatestVersion();
	static bool isDatabaseSetup();

	static bool optimizeTables();
	// Throws world_schema::SetupError when a migration cannot run in an additional world, or its views cannot be created.
	static void updateDatabase(const world_schema::World &world);

	static bool getDatabaseConfig(const std::string &config, int32_t &value);
	static void registerDatabaseConfig(const std::string &config, int32_t value);
};
