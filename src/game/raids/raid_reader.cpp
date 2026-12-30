/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/raids/raid_reader.hpp"

#include "game/raids/raid.hpp"
#include "lua/scripts/luascript.hpp"
#include "utils/pugicast.hpp"
#include "utils/tools.hpp"
#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <limits>
	#include <string_view>
	#include <utility>

	#include <fmt/format.h>
	#include <pugixml.hpp>
#endif

namespace {
	// Where the files are and who loads the scripts.
	struct RaidSource {
		const std::string &directory;
		LuaScriptInterface &lua;
	};

	struct TextType {
		const char* name;
		MessageClasses type;
	};

	constexpr MessageClasses defaultTextType = MESSAGE_EVENT_ADVANCE;
	constexpr std::array textTypes {
		TextType { "warning", MESSAGE_GAME_HIGHLIGHT },
		TextType { "event", MESSAGE_EVENT_ADVANCE },
		TextType { "default", MESSAGE_EVENT_ADVANCE },
		TextType { "description", MESSAGE_LOOK },
		TextType { "smallstatus", MESSAGE_FAILURE },
		TextType { "redconsole", MESSAGE_GAMEMASTER_CONSOLE },
	};

	// The names of the attributes with the x, the y and the z of one place, which are all required.
	using PlaceNames = std::array<const char*, 3>;
	constexpr PlaceNames monsterPlace { "x", "y", "z" };
	constexpr PlaceNames centerPlace { "centerx", "centery", "centerz" };
	constexpr PlaceNames fromPlace { "fromx", "fromy", "fromz" };
	constexpr PlaceNames toPlace { "tox", "toy", "toz" };

	// Ends the log about an attribute that is missing.
	constexpr std::string_view ofAnnounce = " for announce event";
	constexpr std::string_view ofSingleSpawn = " for singlespawn event";
	constexpr std::string_view ofAreaSpawn = " for areaspawn event";
	constexpr std::string_view ofMonster = " for monster node";

	// The file is written by hand, so the case of these words does not matter.
	[[nodiscard]] bool isSameWord(const char* first, const char* second) {
		return strcasecmp(first, second) == 0;
	}

	[[nodiscard]] bool openDocument(pugi::xml_document &document, const std::string &file) {
		const auto result = document.load_file(file.c_str());
		if (!result) {
			printXMLError("Raids::loadFromXml", file, result);
		}
		return static_cast<bool>(result);
	}

	template <typename T>
	[[nodiscard]] T readNumber(const pugi::xml_attribute &attribute) {
		return pugi::cast<T>(attribute.value());
	}

	// An attribute that can be missing without a log.
	[[nodiscard]] uint32_t readAmount(const pugi::xml_node &node, const char* name) {
		const auto attribute = node.attribute(name);
		return attribute ? readNumber<uint32_t>(attribute) : 0;
	}

	[[nodiscard]] pugi::xml_attribute findRequired(const pugi::xml_node &node, const char* name, std::string_view ofWhat = {}) {
		const auto attribute = node.attribute(name);
		if (!attribute) {
			g_logger().error("[Raids] '{}' tag missing{}", name, ofWhat);
		}
		return attribute;
	}

	[[nodiscard]] std::optional<Position> readPlace(const pugi::xml_node &node, const PlaceNames &names, std::string_view ofWhat) {
		std::array<uint16_t, 3> coordinates {};
		for (size_t axis = 0; axis < names.size(); ++axis) {
			const auto attribute = findRequired(node, names[axis], ofWhat);
			if (!attribute) {
				return std::nullopt;
			}
			coordinates[axis] = readNumber<uint16_t>(attribute);
		}
		return Position(coordinates[0], coordinates[1], static_cast<uint8_t>(coordinates[2]));
	}

	[[nodiscard]] MessageClasses readTextType(const pugi::xml_node &node) {
		const auto attribute = node.attribute("type");
		if (!attribute) {
			g_logger().warn("[Raids] 'type' tag missing for announce event, using default: {}", fmt::underlying(defaultTextType));
			return defaultTextType;
		}

		const auto known = std::ranges::find_if(textTypes, [&attribute](const TextType &candidate) {
			return isSameWord(candidate.name, attribute.value());
		});
		if (known == textTypes.end()) {
			g_logger().warn("[Raids] Unknown type tag missing for announce event, using default: {}", fmt::underlying(defaultTextType));
			return defaultTextType;
		}
		return known->type;
	}

	[[nodiscard]] std::optional<RaidAction> readAnnouncement(const pugi::xml_node &node, const RaidSource &) {
		const auto message = findRequired(node, "message", ofAnnounce);
		if (!message) {
			return std::nullopt;
		}
		return RaidAnnouncement { .text = message.value(), .type = readTextType(node) };
	}

	[[nodiscard]] std::optional<RaidAction> readMonster(const pugi::xml_node &node, const RaidSource &) {
		const auto name = findRequired(node, "name", ofSingleSpawn);
		if (!name) {
			return std::nullopt;
		}

		const auto position = readPlace(node, monsterPlace, ofSingleSpawn);
		if (!position) {
			return std::nullopt;
		}
		return RaidMonster { .name = name.value(), .position = *position };
	}

	// Stops at the border of the map.
	[[nodiscard]] uint16_t moveCoordinate(uint16_t coordinate, int64_t distance) {
		return static_cast<uint16_t>(std::clamp<int64_t>(coordinate + distance, 0, std::numeric_limits<uint16_t>::max()));
	}

	[[nodiscard]] std::optional<RaidArea> readSquare(const pugi::xml_node &node, int64_t radius) {
		const auto center = readPlace(node, centerPlace, ofAreaSpawn);
		if (!center) {
			return std::nullopt;
		}
		return RaidArea {
			.from = { moveCoordinate(center->x, -radius), moveCoordinate(center->y, -radius), center->z },
			.to = { moveCoordinate(center->x, radius), moveCoordinate(center->y, radius), center->z },
		};
	}

	[[nodiscard]] std::optional<RaidArea> readCorners(const pugi::xml_node &node) {
		const auto from = readPlace(node, fromPlace, ofAreaSpawn);
		if (!from) {
			return std::nullopt;
		}

		const auto to = readPlace(node, toPlace, ofAreaSpawn);
		if (!to) {
			return std::nullopt;
		}
		return RaidArea { .from = *from, .to = *to };
	}

	[[nodiscard]] std::optional<RaidMonsterGroup> readGroup(const pugi::xml_node &node) {
		const auto name = findRequired(node, "name", ofMonster);
		if (!name) {
			return std::nullopt;
		}

		auto minAmount = readAmount(node, "minamount");
		auto maxAmount = readAmount(node, "maxamount");
		if (minAmount == 0 && maxAmount == 0) {
			const auto amount = findRequired(node, "amount", ofMonster);
			if (!amount) {
				return std::nullopt;
			}
			minAmount = readNumber<uint32_t>(amount);
			maxAmount = minAmount;
		}

		// A number that does not fit becomes negative, and then it means no monsters.
		return RaidMonsterGroup {
			.name = name.value(),
			.minAmount = static_cast<int32_t>(minAmount),
			.maxAmount = static_cast<int32_t>(maxAmount),
		};
	}

	[[nodiscard]] std::optional<RaidAction> readArea(const pugi::xml_node &node, const RaidSource &) {
		const auto radius = node.attribute("radius");
		auto area = radius ? readSquare(node, readNumber<int32_t>(radius)) : readCorners(node);
		if (!area) {
			return std::nullopt;
		}

		for (const auto &child : node.children()) {
			auto group = readGroup(child);
			if (!group) {
				return std::nullopt;
			}
			area->groups.push_back(std::move(*group));
		}
		return std::move(*area);
	}

	// The number of the function, which the interface keeps.
	[[nodiscard]] std::optional<int32_t> loadCallback(LuaScriptInterface &lua, const std::string &file, const std::string &scriptName) {
		if (lua.loadFile(file, scriptName) != 0) {
			g_logger().warn("[Raids] Can not load script: {}", file);
			g_logger().warn(lua.getLastLuaError());
			return std::nullopt;
		}

		constexpr auto callbackName = "onRaid";
		const auto callback = lua.getEvent(callbackName);
		if (callback == -1) {
			g_logger().warn("[Raids] Event {} not found {}", callbackName, file);
			return std::nullopt;
		}
		return callback;
	}

	[[nodiscard]] std::optional<RaidAction> readScript(const pugi::xml_node &node, const RaidSource &source) {
		const auto script = node.attribute("script");
		if (!script) {
			g_logger().error("[Raids] No script file found for raid");
			return std::nullopt;
		}

		std::string name = script.value();
		const auto callback = loadCallback(source.lua, source.directory + "scripts/" + name, name);
		if (!callback) {
			g_logger().error("[Raids] can not load raid script: {}", name);
			return std::nullopt;
		}
		return RaidScript { .name = std::move(name), .callback = *callback };
	}

	struct StepElement {
		const char* name;
		std::optional<RaidAction> (*read)(const pugi::xml_node &node, const RaidSource &source);
	};

	constexpr std::array stepElements {
		StepElement { "announce", readAnnouncement },
		StepElement { "singlespawn", readMonster },
		StepElement { "areaspawn", readArea },
		StepElement { "script", readScript },
	};

	[[nodiscard]] std::optional<RaidStep> readStep(const pugi::xml_node &node, const StepElement &element, const RaidSource &source) {
		const auto delay = findRequired(node, "delay");
		if (!delay) {
			return std::nullopt;
		}

		const auto time = std::max(minRaidStepWait, readNumber<uint32_t>(delay));
		auto action = element.read(node, source);
		if (!action) {
			return std::nullopt;
		}
		return RaidStep { .time = time, .action = std::move(*action) };
	}

	// Nothing when the file cannot be read. A file without steps is right.
	[[nodiscard]] std::optional<std::vector<RaidStep>> readSteps(const std::string &file, const RaidSource &source) {
		pugi::xml_document document;
		if (!openDocument(document, file)) {
			return std::nullopt;
		}

		std::vector<RaidStep> steps;
		for (const auto &node : document.child("raid").children()) {
			const auto element = std::ranges::find_if(stepElements, [&node](const StepElement &candidate) {
				return isSameWord(candidate.name, node.name());
			});
			if (element == stepElements.end()) {
				continue;
			}

			if (auto step = readStep(node, *element, source)) {
				steps.push_back(std::move(*step));
			} else {
				g_logger().error("[Raids] In file: {}, eventNode: {}", file, node.name());
			}
		}

		std::ranges::stable_sort(steps, {}, &RaidStep::time);
		return steps;
	}

	[[nodiscard]] std::string readFileName(const pugi::xml_node &node, const std::string &raidName) {
		if (const auto file = node.attribute("file")) {
			return file.value();
		}

		auto defaultName = raidName + ".xml";
		g_logger().warn("[Raids] 'file' tag missing for raid: {} using default: {}", raidName, defaultName);
		return defaultName;
	}

	[[nodiscard]] uint32_t readMargin(const pugi::xml_node &node, const std::string &raidName) {
		const auto margin = node.attribute("margin");
		if (!margin) {
			g_logger().warn("[Raids] 'margin' tag missing for raid: {}", raidName);
			return 0;
		}

		constexpr uint32_t millisecondsInMinute = 60 * 1000;
		return readNumber<uint32_t>(margin) * millisecondsInMinute;
	}

	[[nodiscard]] std::optional<Raid> readRaid(const pugi::xml_node &node, const RaidSource &source) {
		const auto name = findRequired(node, "name", " for raid");
		if (!name) {
			return std::nullopt;
		}

		Raid raid { .name = name.value() };
		const auto fileName = readFileName(node, raid.name);

		constexpr uint32_t secondsInMinute = 60;
		raid.interval = readNumber<uint32_t>(node.attribute("interval2")) * secondsInMinute;
		if (raid.interval == 0) {
			g_logger().error("[Raids] 'interval2' tag missing or zero (would divide by 0) for raid: {}", raid.name);
			return std::nullopt;
		}

		raid.margin = readMargin(node, raid.name);
		raid.repeats = booleanString(node.attribute("repeat").value());

		auto steps = readSteps(source.directory + fileName, source);
		if (!steps) {
			g_logger().error("[Raids] Failed to load raid: {}", raid.name);
			return std::nullopt;
		}
		raid.steps = std::move(*steps);
		return raid;
	}
}

std::optional<std::vector<Raid>> readRaids(const std::string &directory, LuaScriptInterface &lua) {
	pugi::xml_document document;
	if (!openDocument(document, directory + "raids.xml")) {
		return std::nullopt;
	}

	std::vector<Raid> raids;
	const RaidSource source { .directory = directory, .lua = lua };
	for (const auto &node : document.child("raids").children()) {
		if (auto raid = readRaid(node, source)) {
			raids.push_back(std::move(*raid));
		}
	}
	return raids;
}
