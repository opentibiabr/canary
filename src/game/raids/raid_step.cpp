/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/raids/raid_step.hpp"

#include "creatures/monsters/monster.hpp"
#include "game/game.hpp"
#include "game/raids/raid.hpp"
#include "game/raids/raid_markers.hpp"
#include "items/tile.hpp"
#include "lua/scripts/luascript.hpp"
#include "server/network/webhook/webhook.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
	#include <optional>
	#include <variant>
#endif

namespace {
	[[nodiscard]] std::shared_ptr<Tile> drawTile(const RaidArea &area) {
		const auto x = static_cast<uint16_t>(uniform_random(area.from.x, area.to.x));
		const auto y = static_cast<uint16_t>(uniform_random(area.from.y, area.to.y));
		const auto z = static_cast<uint8_t>(uniform_random(area.from.z, area.to.z));
		return g_game().map.getTile(x, y, z);
	}

	[[nodiscard]] bool isFree(const Tile &tile) {
		return !tile.isMovableBlocking() && !tile.hasFlag(TILESTATE_PROTECTIONZONE) && !tile.getTopCreature();
	}

	// False when the monster has no place after some tries. This is not an error, because the area can be full.
	[[nodiscard]] bool placeInArea(const std::shared_ptr<Monster> &monster, const RaidArea &area) {
		constexpr int maxTries = 10;
		for (int tries = 0; tries < maxTries; ++tries) {
			const auto tile = drawTile(area);
			if (tile && isFree(*tile) && g_game().placeCreature(monster, tile->getPosition(), false, true)) {
				return true;
			}
		}
		return false;
	}

	// One function for each kind of action. Each one tells if the raid can go on.
	struct StepPerformer {
		LuaScriptInterface &m_lua;
		RaidMarkers &m_markers;

		[[nodiscard]] bool operator()(const RaidAnnouncement &announcement) const {
			g_game().broadcastMessage(announcement.text, announcement.type);
			g_webhook().sendMessage(":space_invader: " + announcement.text);
			return true;
		}

		[[nodiscard]] bool operator()(const RaidMonster &spawn) const {
			const auto monster = Monster::createMonster(spawn.name);
			if (!monster || !g_game().placeCreature(monster, spawn.position, false, true)) {
				g_logger().error("[Raids] Cant create monster {}", spawn.name);
				return false;
			}

			monster->setForgeMonster(false);
			monster->onSpawn(spawn.position);
			m_markers.add(monster, monster->getPosition());
			return true;
		}

		[[nodiscard]] bool operator()(const RaidArea &area) const {
			// The client shows one mark for the whole area, in the place of the first monster.
			std::optional<Position> mark;
			for (const auto &group : area.groups) {
				const auto amount = uniform_random(group.minAmount, group.maxAmount);
				for (int32_t count = 0; count < amount; ++count) {
					const auto monster = Monster::createMonster(group.name);
					if (!monster) {
						g_logger().error("[Raids] Can't create monster {}", group.name);
						return false;
					}
					if (!placeInArea(monster, area)) {
						continue;
					}

					monster->setForgeMonster(false);
					if (!mark) {
						mark = monster->getPosition();
					}
					m_markers.add(monster, *mark);
				}
			}
			return true;
		}

		[[nodiscard]] bool operator()(const RaidScript &script) const {
			if (!Lua::reserveScriptEnv()) {
				g_logger().error("[Raids] Script with name {} Call stack overflow. Too many lua script calls being nested.", script.name);
				return false;
			}

			Lua::getScriptEnv()->setScriptId(script.callback, &m_lua);
			m_lua.pushFunction(script.callback);
			return m_lua.callFunction(0);
		}
	};
}

bool performRaidStep(const RaidStep &step, LuaScriptInterface &lua, RaidMarkers &markers) {
	return std::visit(StepPerformer { lua, markers }, step.action);
}
