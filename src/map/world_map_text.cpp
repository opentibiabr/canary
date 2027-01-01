/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "map/world_map_text.hpp"

#include <concepts>
#include <system_error>

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <charconv>
	#include <limits>
	#include <unordered_map>
	#include <utility>
	#include <vector>

	#include <fmt/format.h>
	#include <nlohmann/json.hpp>
#endif

namespace {

	using WorldMapText::Block;
	using WorldMapText::Error;
	using WorldMapText::Origin;

	constexpr uint16_t BLOCK_SIZE = 128;
	constexpr uint16_t COLUMN_MASK = 0xFF00;
	constexpr uint8_t LAST_FLOOR = 15;
	constexpr int CONTAINER_DEPTH_LIMIT = 100;
	constexpr size_t MAX_QUOTED_LENGTH = 80;

	constexpr char ESCAPE = '\xFD';
	constexpr char NODE_START = '\xFE';
	constexpr char NODE_END = '\xFF';

	enum class Node : uint8_t {
		Root = 0,
		MapData = 2,
		TileArea = 4,
		Tile = 5,
		Item = 6,
		Towns = 12,
		Town = 13,
		HouseTile = 14,
		Waypoints = 15,
		Waypoint = 16,
		TileZone = 19,
	};

	constexpr char TILE_FLAGS = 3;
	constexpr char TILE_ITEM = 9;

	enum class Value : uint8_t {
		Byte,
		Short,
		Long,
		Text,
		Place,
	};

	struct Attribute {
		std::string_view name;
		char code;
		Value value;
	};

	constexpr std::array<Attribute, 16> ITEM_ATTRIBUTES { {
		{ "aid", 4, Value::Short },
		{ "uid", 5, Value::Short },
		{ "text", 6, Value::Text },
		{ "desc", 7, Value::Text },
		{ "to", 8, Value::Place },
		{ "depot", 10, Value::Short },
		{ "runes", 12, Value::Byte },
		{ "door", 14, Value::Byte },
		{ "count", 15, Value::Byte },
		{ "duration", 16, Value::Long },
		{ "decaying", 17, Value::Byte },
		{ "written", 18, Value::Long },
		{ "writer", 19, Value::Text },
		{ "sleeper", 20, Value::Long },
		{ "sleepstart", 21, Value::Long },
		{ "charges", 22, Value::Short },
	} };

	constexpr std::array<std::pair<std::string_view, uint32_t>, 6> TILE_FLAG_VALUES { {
		{ "pz", 1 },
		{ "bit2", 2 },
		{ "nopvp", 4 },
		{ "nologout", 8 },
		{ "pvp", 16 },
		{ "refresh", 32 },
	} };

	constexpr std::array<std::pair<std::string_view, char>, 5> MAP_ATTRIBUTES { {
		{ "description", 1 },
		{ "monsters", 11 },
		{ "houses", 13 },
		{ "npcs", 23 },
		{ "zones", 24 },
	} };

	[[nodiscard]] bool isDigit(char c) {
		return c >= '0' && c <= '9';
	}

	[[nodiscard]] bool isLowerLetter(char c) {
		return c >= 'a' && c <= 'z';
	}

	[[nodiscard]] bool isWord(char c) {
		return isDigit(c) || isLowerLetter(c) || (c >= 'A' && c <= 'Z') || c == '_' || c == ',';
	}

	/// The part of `text` before `separator`, which leaves `text` together with it. Without a separator it is all of `text`.
	[[nodiscard]] std::string_view takeUntil(std::string_view &text, char separator) {
		const auto end = text.find(separator);
		const auto part = text.substr(0, end);
		text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
		return part;
	}

	template <std::unsigned_integral T>
	[[nodiscard]] T parseNumber(std::string_view text) {
		T number {};
		const auto* end = text.data() + text.size();
		if (const auto [last, error] = std::from_chars(text.data(), end, number); error != std::errc {} || last != end) {
			throw Error(fmt::format("'{}' is not a number from 0 to {}", text.substr(0, MAX_QUOTED_LENGTH), std::numeric_limits<T>::max()));
		}
		return number;
	}

	template <std::unsigned_integral T>
	void appendNumber(std::string &out, T number) {
		for (size_t byte = 0; byte < sizeof(T); ++byte) {
			out += static_cast<char>(number >> (8 * byte) & 0xFF);
		}
	}

	void appendEscaped(std::string &out, std::string_view data) {
		for (const char c : data) {
			if (static_cast<uint8_t>(c) >= static_cast<uint8_t>(ESCAPE)) {
				out += ESCAPE;
			}
			out += c;
		}
	}

	void openNode(std::string &out, Node node) {
		out += NODE_START;
		out += static_cast<char>(node);
	}

	void appendNode(std::string &out, Node node, std::string_view data) {
		openNode(out, node);
		appendEscaped(out, data);
		out += NODE_END;
	}

	void appendPlace(std::string &out, std::string_view text) {
		const auto x = takeUntil(text, ',');
		const auto y = takeUntil(text, ',');
		appendNumber(out, parseNumber<uint16_t>(x));
		appendNumber(out, parseNumber<uint16_t>(y));
		appendNumber(out, parseNumber<uint8_t>(text));
	}

	/// A JSON string -> its length and its characters, which an OTBM file keeps as Latin-1.
	void appendText(std::string &out, std::string_view quoted) {
		const auto json = nlohmann::json::parse(quoted, nullptr, false);
		if (!json.is_string()) {
			throw Error(fmt::format("{} is not a text in quotes", quoted.substr(0, MAX_QUOTED_LENGTH)));
		}

		const auto &utf8 = json.get_ref<const std::string &>();
		std::string latin;
		latin.reserve(utf8.size());
		for (std::string_view rest = utf8; !rest.empty();) {
			const auto byte = static_cast<uint8_t>(rest[0]);
			if (byte < 0x80) {
				latin += rest[0];
				rest.remove_prefix(1);
			} else if ((byte == 0xC2 || byte == 0xC3) && rest.size() > 1) {
				latin += static_cast<char>((byte & 0x03) << 6 | (static_cast<uint8_t>(rest[1]) & 0x3F));
				rest.remove_prefix(2);
			} else {
				throw Error(fmt::format("{} has a letter that the map cannot keep", quoted.substr(0, MAX_QUOTED_LENGTH)));
			}
		}

		if (latin.size() > std::numeric_limits<uint16_t>::max()) {
			throw Error("a text is too long");
		}
		appendNumber(out, static_cast<uint16_t>(latin.size()));
		out += latin;
	}

	/// The bytes of a square: `kind` goes before its coordinates and `body` after them.
	struct Square {
		Node kind = Node::Tile;
		std::string body;
	};

	class SquareParser {
	public:
		SquareParser(std::string_view content, std::span<const uint32_t> sortedGroundItems) :
			text(content), groundItems(sortedGroundItems) { }

		[[nodiscard]] Square parse() {
			Square square;
			std::string house;
			std::string flags;
			std::string items;
			std::string zones;

			while (!atEnd()) {
				if (skip(' ')) {
					continue;
				}
				if (isDigit(peek())) {
					const auto item = parseItem(0);
					// The editor keeps a plain ground item in the square itself instead of giving it a node.
					if (items.empty() && item.plain && std::ranges::binary_search(groundItems, item.id)) {
						items += TILE_ITEM;
						appendEscapedNumber(items, item.id);
					} else {
						items += item.bytes;
					}
					continue;
				}

				const auto key = parseKey();
				if (key == "house") {
					square.kind = Node::HouseTile;
					house.clear();
					appendEscapedNumber(house, parseNumber<uint32_t>(parseValue()));
				} else if (key == "flags") {
					flags = TILE_FLAGS;
					appendEscapedNumber(flags, parseFlags(parseValue()));
				} else if (key == "zone") {
					appendZones(zones, parseValue());
				} else {
					throw Error(fmt::format("misplaced {}=", key));
				}
			}

			square.body = house + flags + items + zones + NODE_END;
			return square;
		}

	private:
		struct Item {
			uint16_t id = 0;
			bool plain = true;
			std::string bytes;
		};

		[[nodiscard]] bool atEnd() const {
			return at >= text.size();
		}

		[[nodiscard]] char peek() const {
			if (atEnd()) {
				throw Error("a bracket is not closed");
			}
			return text[at];
		}

		[[nodiscard]] bool skip(char expected) {
			if (atEnd() || text[at] != expected) {
				return false;
			}
			++at;
			return true;
		}

		template <typename Predicate>
		[[nodiscard]] std::string_view takeWhile(Predicate accepts) {
			const auto start = at;
			while (!atEnd() && accepts(text[at])) {
				++at;
			}
			return text.substr(start, at - start);
		}

		[[nodiscard]] std::string_view parseKey() {
			const auto start = at;
			const auto key = takeWhile(isLowerLetter);
			if (key.empty() || !skip('=')) {
				throw Error(fmt::format("cannot read '{}'", text.substr(start, 30)));
			}
			return key;
		}

		/// A text with its quotes, or a run of letters, digits and commas.
		[[nodiscard]] std::string_view parseValue() {
			const auto start = at;
			if (!skip('"')) {
				return takeWhile(isWord);
			}
			while (!skip('"')) {
				if (skip('\\') && atEnd()) {
					break;
				}
				if (atEnd()) {
					throw Error("a text has no closing quote");
				}
				++at;
			}
			return text.substr(start, at - start);
		}

		[[nodiscard]] Item parseItem(int depth) {
			if (depth > CONTAINER_DEPTH_LIMIT) {
				throw Error("too many containers inside containers");
			}

			Item item;
			item.id = parseNumber<uint16_t>(takeWhile(isDigit));
			std::string data;
			appendNumber(data, item.id);
			if (skip('(')) {
				item.plain = false;
				while (!skip(')')) {
					if (peek() != ' ') {
						parseAttribute(data);
					} else {
						++at;
					}
				}
			}

			openNode(item.bytes, Node::Item);
			appendEscaped(item.bytes, data);
			if (skip('[')) {
				item.plain = false;
				while (!skip(']')) {
					if (peek() != ' ') {
						item.bytes += parseItem(depth + 1).bytes;
					} else {
						++at;
					}
				}
			}
			item.bytes += NODE_END;
			return item;
		}

		void parseAttribute(std::string &data) {
			const auto key = parseKey();
			const auto attribute = std::ranges::find(ITEM_ATTRIBUTES, key, &Attribute::name);
			if (attribute == ITEM_ATTRIBUTES.end()) {
				throw Error(fmt::format("an item has no {}=", key));
			}

			const auto value = parseValue();
			data += attribute->code;
			switch (attribute->value) {
				case Value::Byte:
					appendNumber(data, parseNumber<uint8_t>(value));
					break;
				case Value::Short:
					appendNumber(data, parseNumber<uint16_t>(value));
					break;
				case Value::Long:
					appendNumber(data, parseNumber<uint32_t>(value));
					break;
				case Value::Text:
					appendText(data, value);
					break;
				case Value::Place:
					appendPlace(data, value);
					break;
			}
		}

		[[nodiscard]] static uint32_t parseFlags(std::string_view names) {
			uint32_t flags = 0;
			for (bool more = true; more;) {
				more = names.find(',') != std::string_view::npos;
				const auto name = takeUntil(names, ',');
				const auto flag = std::ranges::find(TILE_FLAG_VALUES, name, &std::pair<std::string_view, uint32_t>::first);
				if (flag == TILE_FLAG_VALUES.end()) {
					throw Error(fmt::format("there is no flag '{}'", name));
				}
				flags += flag->second;
			}
			return flags;
		}

		static void appendZones(std::string &out, std::string_view numbers) {
			std::string ids;
			for (bool more = true; more;) {
				more = numbers.find(',') != std::string_view::npos;
				appendNumber(ids, parseNumber<uint16_t>(takeUntil(numbers, ',')));
			}

			const auto count = ids.size() / sizeof(uint16_t);
			if (count > std::numeric_limits<uint16_t>::max()) {
				throw Error("a square has too many zones");
			}
			std::string data;
			appendNumber(data, static_cast<uint16_t>(count));
			appendNode(out, Node::TileZone, data + ids);
		}

		template <std::unsigned_integral T>
		static void appendEscapedNumber(std::string &out, T number) {
			std::string data;
			appendNumber(data, number);
			appendEscaped(out, data);
		}

		std::string_view text;
		std::span<const uint32_t> groundItems;
		size_t at = 0;
	};

	/// A line such as `32369-32372,32240 flags=pz 409`.
	struct Run {
		uint32_t firstX = 0;
		uint32_t lastX = 0;
		uint32_t y = 0;
		std::string_view content;
	};

	[[nodiscard]] Run parseRun(std::string_view line) {
		auto rest = line;
		auto columns = takeUntil(rest, ',');
		const auto row = takeUntil(rest, ' ');
		if (rest.empty()) {
			throw Error(fmt::format("cannot read '{}'", line.substr(0, MAX_QUOTED_LENGTH)));
		}

		const auto isRange = columns.find('-') != std::string_view::npos;
		const auto first = takeUntil(columns, '-');
		Run run;
		run.firstX = parseNumber<uint32_t>(first);
		run.lastX = isRange ? parseNumber<uint32_t>(columns) : run.firstX;
		run.y = parseNumber<uint32_t>(row);
		run.content = rest;
		return run;
	}

	/// The squares of a column, in the order of the file: 4x4 group, floor, x, y.
	class Column {
	public:
		explicit Column(std::span<const uint32_t> sortedGroundItems) :
			groundItems(sortedGroundItems) { }

		void add(const Block &block) {
			if (block.text.empty()) {
				return;
			}

			std::string_view rest = block.text;
			const auto &origin = block.origin;
			const auto title = fmt::format("# area {},{},{} size {}", origin.x, origin.y, origin.z, BLOCK_SIZE);
			if (takeUntil(rest, '\n') != title) {
				throw Error(fmt::format("{}: the first line must be '{}'", block.path, title));
			}
			if (!rest.empty() && !rest.ends_with('\n')) {
				throw Error(fmt::format("{}: the last line needs a line break", block.path));
			}

			size_t number = 1;
			while (!rest.empty()) {
				++number;
				try {
					add(origin, parseRun(takeUntil(rest, '\n')));
				} catch (const Error &error) {
					throw Error(fmt::format("{}:{}: {}", block.path, number, error.what()));
				}
			}
		}

		[[nodiscard]] std::string pack(uint16_t columnX, uint16_t columnY) const {
			std::string out;
			int floor = -1;
			for (size_t group = 0; group < GROUPS; ++group) {
				if (!usedGroups[group]) {
					continue;
				}
				if (const auto groupFloor = static_cast<int>(group % FLOORS); groupFloor != floor) {
					if (floor >= 0) {
						out += NODE_END;
					}
					floor = groupFloor;
					openArea(out, columnX, columnY, static_cast<uint8_t>(floor));
				}
				for (size_t square = 0; square < GROUP_SQUARES; ++square) {
					appendSquare(out, group, square);
				}
			}
			if (floor >= 0) {
				out += NODE_END;
			}
			return out;
		}

	private:
		static constexpr size_t FLOORS = 16;
		static constexpr size_t GROUPS = 64 * 64 * FLOORS;
		static constexpr size_t GROUP_SQUARES = 16;

		void add(const Origin &origin, const Run &run) {
			const auto inside = [](uint32_t value, uint32_t start) {
				return value >= start && value < start + BLOCK_SIZE;
			};
			if (!inside(run.firstX, origin.x) || !inside(run.lastX, origin.x) || run.firstX > run.lastX || !inside(run.y, origin.y)) {
				throw Error(fmt::format("{}-{},{} is outside this file", run.firstX, run.lastX, run.y));
			}

			// The same content repeats in thousands of squares.
			auto known = squares.find(run.content);
			if (known == squares.end()) {
				auto square = run.content == "empty" ? Square { Node::Tile, std::string(1, NODE_END) } : SquareParser(run.content, groundItems).parse();
				known = squares.try_emplace(run.content, std::move(square)).first;
			}

			for (auto x = run.firstX; x <= run.lastX; ++x) {
				const auto group = groupOf(x & 0xFF, run.y & 0xFF) * FLOORS + origin.z;
				auto &cell = cells[group * GROUP_SQUARES + ((x & 3) << 2 | (run.y & 3))];
				if (cell) {
					throw Error(fmt::format("{},{} appears twice", x, run.y));
				}
				cell = &known->second;
				usedGroups[group] = true;
			}
		}

		/// The place of a 4x4 group in the quadtree of the map editor.
		[[nodiscard]] static size_t groupOf(uint32_t x, uint32_t y) {
			size_t place = 0;
			for (int shift = 6; shift > 0; shift -= 2) {
				place = place << 4 | (y >> shift & 3) << 2 | (x >> shift & 3);
			}
			return place;
		}

		static void openArea(std::string &out, uint16_t x, uint16_t y, uint8_t z) {
			std::string place;
			appendNumber(place, x);
			appendNumber(place, y);
			appendNumber(place, z);
			openNode(out, Node::TileArea);
			appendEscaped(out, place);
		}

		void appendSquare(std::string &out, size_t group, size_t square) const {
			const auto* cell = cells[group * GROUP_SQUARES + square];
			if (!cell) {
				return;
			}

			uint8_t x = 0;
			uint8_t y = 0;
			const auto leaf = group / FLOORS;
			for (int level = 0; level < 3; ++level) {
				x |= (leaf >> (4 * level) & 3) << (2 * level + 2);
				y |= (leaf >> (4 * level + 2) & 3) << (2 * level + 2);
			}
			x |= square >> 2;
			y |= square & 3;

			openNode(out, cell->kind);
			const std::array<char, 2> place { static_cast<char>(x), static_cast<char>(y) };
			appendEscaped(out, { place.data(), place.size() });
			out += cell->body;
		}

		std::span<const uint32_t> groundItems;
		std::unordered_map<std::string_view, Square> squares;
		std::vector<const Square*> cells = std::vector<const Square*>(GROUPS * GROUP_SQUARES);
		std::vector<bool> usedGroups = std::vector<bool>(GROUPS);
	};

	/// The lines of world.txt: what the map has before and after its squares.
	class WorldParser {
	public:
		void add(std::string_view line) {
			const auto word = takeUntil(line, ' ');
			if (const auto attribute = std::ranges::find(MAP_ATTRIBUTES, word, &std::pair<std::string_view, char>::first); attribute != MAP_ATTRIBUTES.end()) {
				attributes += attribute->second;
				appendText(attributes, line);
			} else if (word == "town") {
				addTown(line);
			} else if (word == "waypoint") {
				addWaypoint(line);
			} else if (word == "magic") {
				setMagic(line);
			} else if (word == "version") {
				setVersion(line);
			} else if (word == "size") {
				setPair<uint16_t>(size, line);
			} else if (word == "items") {
				setItems(line);
			} else {
				throw Error(fmt::format("unknown word '{}'", word.substr(0, MAX_QUOTED_LENGTH)));
			}
		}

		[[nodiscard]] WorldMapText::World pack() const {
			if (magic.empty() || version.empty() || size.empty() || items.empty()) {
				throw Error("map/world.txt: magic, version, size or items is missing");
			}

			WorldMapText::World world;
			world.header = magic;
			openNode(world.header, Node::Root);
			appendEscaped(world.header, version + size + items);
			openNode(world.header, Node::MapData);
			appendEscaped(world.header, attributes);

			openNode(world.trailer, Node::Towns);
			world.trailer += towns + NODE_END;
			openNode(world.trailer, Node::Waypoints);
			world.trailer += waypoints + NODE_END;
			world.trailer += NODE_END; // map data
			world.trailer += NODE_END; // root
			return world;
		}

	private:
		void addTown(std::string_view line) {
			const auto id = takeUntil(line, ' ');
			const auto place = takeUntil(line, ' ');
			std::string town;
			appendNumber(town, parseNumber<uint32_t>(id));
			appendText(town, line);
			appendPlace(town, place);
			appendNode(towns, Node::Town, town);
		}

		void addWaypoint(std::string_view line) {
			const auto place = takeUntil(line, ' ');
			std::string waypoint;
			appendText(waypoint, line);
			appendPlace(waypoint, place);
			appendNode(waypoints, Node::Waypoint, waypoint);
		}

		void setMagic(std::string_view line) {
			constexpr size_t MAGIC_DIGITS = 8;
			if (line.size() != MAGIC_DIGITS) {
				throw Error("magic must have 8 digits");
			}
			magic.clear();
			for (size_t digit = 0; digit < MAGIC_DIGITS; digit += 2) {
				uint8_t byte = 0;
				const auto* end = line.data() + digit + 2;
				if (const auto [last, error] = std::from_chars(line.data() + digit, end, byte, 16); error != std::errc {} || last != end) {
					throw Error("magic must be hexadecimal");
				}
				magic += static_cast<char>(byte);
			}
		}

		// A map that IOMap::loadMap refuses must not take the place of one that it opens.
		void setVersion(std::string_view line) {
			constexpr uint32_t NEWEST_VERSION = 5;
			const auto number = parseNumber<uint32_t>(line);
			if (number > NEWEST_VERSION) {
				throw Error(fmt::format("the server does not open version {}, only up to {}", number, NEWEST_VERSION));
			}
			version.clear();
			appendNumber(version, number);
		}

		void setItems(std::string_view line) {
			constexpr uint32_t OLDEST_ITEMS = 3;
			auto rest = line;
			if (const auto major = parseNumber<uint32_t>(takeUntil(rest, ',')); major < OLDEST_ITEMS) {
				throw Error(fmt::format("the server does not open items {}, only from {}", major, OLDEST_ITEMS));
			}
			setPair<uint32_t>(items, line);
		}

		template <typename Number>
		static void setPair(std::string &out, std::string_view line) {
			const auto first = takeUntil(line, ',');
			out.clear();
			appendNumber(out, parseNumber<Number>(first));
			appendNumber(out, parseNumber<Number>(line));
		}

		std::string magic;
		std::string version;
		std::string size;
		std::string items;
		std::string attributes;
		std::string towns;
		std::string waypoints;
	};

} // namespace

std::optional<WorldMapText::Origin> WorldMapText::blockOrigin(std::string_view path) {
	// map/32256-32128/07.map
	constexpr size_t LENGTH = 22;
	if (path.size() != LENGTH) {
		return std::nullopt;
	}

	uint16_t x = 0;
	uint16_t y = 0;
	uint8_t z = 0;
	const auto read = [&path](size_t start, size_t length, auto &number) {
		const auto* end = path.data() + start + length;
		const auto [last, error] = std::from_chars(path.data() + start, end, number);
		return error == std::errc {} && last == end;
	};
	if (!read(4, 5, x) || !read(10, 5, y) || !read(16, 2, z) || x % BLOCK_SIZE != 0 || y % BLOCK_SIZE != 0 || z > LAST_FLOOR) {
		return std::nullopt;
	}
	if (path != fmt::format("map/{:05}-{:05}/{:02}.map", x, y, z)) {
		return std::nullopt;
	}
	return Origin { x, y, z };
}

uint32_t WorldMapText::treeOrder(uint16_t x, uint16_t y) {
	uint32_t key = 0;
	for (int shift = 14; shift > 0; shift -= 2) {
		key = key << 4 | (y >> shift & 3) << 2 | (x >> shift & 3);
	}
	return key;
}

std::string WorldMapText::packColumn(std::span<const Block> blocks, std::span<const uint32_t> sortedGroundItems) {
	if (blocks.empty()) {
		return {};
	}

	Column column(sortedGroundItems);
	for (const auto &block : blocks) {
		column.add(block);
	}
	const auto &origin = blocks.front().origin;
	return column.pack(origin.x & COLUMN_MASK, origin.y & COLUMN_MASK);
}

WorldMapText::World WorldMapText::packWorld(std::string_view text) {
	while (text.ends_with('\n')) {
		text.remove_suffix(1);
	}
	WorldParser parser;
	size_t number = 1;
	do {
		try {
			parser.add(takeUntil(text, '\n'));
		} catch (const Error &error) {
			throw Error(fmt::format("map/world.txt:{}: {}", number, error.what()));
		}
		++number;
	} while (!text.empty());
	return parser.pack();
}
