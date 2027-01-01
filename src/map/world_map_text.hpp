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
	#include <optional>
	#include <span>
	#include <stdexcept>
	#include <string>
	#include <string_view>
#endif

/**
 * Turns the text of the world map (docs/maps/world-source.md) into the bytes of an OTBM file.
 * tools/worldmap/otbm.py does the same for the map tool. Both must give the same bytes for the same text.
 */
namespace WorldMapText {

	/// Something in the text that a person has to fix.
	class Error final : public std::runtime_error {
	public:
		using std::runtime_error::runtime_error;
	};

	/// The first square of a file, which covers 128x128 squares of one floor.
	struct Origin {
		uint16_t x = 0;
		uint16_t y = 0;
		uint8_t z = 0;
	};

	struct Block {
		Origin origin;
		std::string path;
		std::string text;
	};

	struct World {
		std::string header;
		std::string trailer;
	};

	/// The place of a file such as `map/32256-32128/07.map`, or nothing when the name is not the one that its place gives it.
	[[nodiscard]] std::optional<Origin> blockOrigin(std::string_view path);

	/// The order of the columns in the file: the quadtree of the map editor.
	[[nodiscard]] uint32_t treeOrder(uint16_t x, uint16_t y);

	/// All floors of a column of 256x256 squares. Empty when the blocks have no square. Throws Error.
	[[nodiscard]] std::string packColumn(std::span<const Block> blocks, std::span<const uint32_t> sortedGroundItems);

	/// What comes before and after the columns, from the text of `map/world.txt`. Throws Error.
	[[nodiscard]] World packWorld(std::string_view text);

} // namespace WorldMapText
