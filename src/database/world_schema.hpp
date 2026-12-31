/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <string>
	#include <string_view>
#endif

// Several worlds with the same accounts (docs/systems/multiworld.md). Each world is a server with its own database. The
// tables of the account exist once, in the database of the main world, and an additional world reads them through views.
// `accountsDatabase` in config.lua names the main database. When it is empty, nothing here runs.
namespace world_schema {
	inline constexpr int32_t MAX_WORLD_ID = 32;
	// Generated player ids of world N start after N times this number, so an id in a shared table means one character only.
	inline constexpr uint32_t PLAYER_IDS_PER_WORLD = 10'000'000;

	struct World {
		std::string database;
		std::string accountsDatabase;
		int32_t id = 0;
	};

	[[nodiscard]] bool isSharedTable(std::string_view table);

	// Name of the table that the statement changes, without its database. Empty when it changes no table.
	[[nodiscard]] std::string changedTable(std::string_view statement);

	// What is wrong with the configuration of the additional world. Empty when it is valid.
	[[nodiscard]] std::string configurationError(const World &world);

	[[nodiscard]] bool isAdditionalWorld();
	[[nodiscard]] World configuredWorld();

	// Makes the database an additional world: the first time it replaces the account tables of a new database with views.
	// `latestMigration` is the version that the main world must already have. Throws std::runtime_error when it is not
	// possible, with the reason for the owner of the server.
	void prepare(const World &world, int32_t latestMigration);

	// A view keeps the columns that its table had when the view was created, so they are created again after the migrations.
	void refreshViews(const World &world);
}
