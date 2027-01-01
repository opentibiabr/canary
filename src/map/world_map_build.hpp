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
	#include <filesystem>
#endif

/**
 * Builds the main map from its text when the server starts (docs/maps/world-source.md).
 * It shares the state file, which says what the map was built from, with tools/worldmap.
 */
namespace WorldMapBuild {

	enum class Result : uint8_t {
		NoText, ///< This map has no text here, or not all of it. Nothing was touched.
		Ready, ///< The map already matches the text.
		Built, ///< The map was made again from the text.
		Kept, ///< The map has something that is not in the text, and was left alone.
		Failed, ///< The text could not be built. A map that was there is still there.
	};

	/// Never throws: what goes wrong is in the log.
	[[nodiscard]] Result prepare(const std::filesystem::path &mapFile, const std::filesystem::path &appearancesFile) noexcept;

} // namespace WorldMapBuild
