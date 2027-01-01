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
	#include <stdexcept>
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

	// The reason why this server cannot be an additional world, for its owner.
	class SetupError final : public std::runtime_error {
	public:
		using std::runtime_error::runtime_error;
	};

	struct World {
		std::string database;
		std::string accountsDatabase;
		int32_t id = 0;
	};

	[[nodiscard]] bool isSharedTable(std::string_view table);

	// Name of the table that the statement changes, without its database. Empty when it changes no table.
	[[nodiscard]] std::string changedTable(std::string_view statement);

	// If an UPDATE, DELETE, DROP, RENAME or WITH uses a shared table together with others. Its text does not always tell which one it changes.
	[[nodiscard]] bool mixesSharedTables(std::string_view statement);

	// What is wrong with the configuration of the additional world. Empty when it is valid.
	[[nodiscard]] std::string configurationError(const World &world);

	[[nodiscard]] bool isAdditionalWorld();
	[[nodiscard]] World configuredWorld();

	// The answer of SHOW CREATE TABLE in the main world, changed to create the empty table in the additional one.
	[[nodiscard]] std::string tableOfWorld(std::string create, std::string_view table, const World &world);

	// The first time, creates the tables of the additional world in its empty database. These throw SetupError.
	// `version` is the newest migration of the server. The main world must have it already, or nothing is changed.
	void prepare(const World &world, int32_t version);

	// A view keeps the columns that its table had when the view was created, so they are created again after the migrations.
	void refreshViews(const World &world);
}
