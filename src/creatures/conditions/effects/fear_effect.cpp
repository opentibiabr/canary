/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/fear_effect.hpp"

#include "creatures/combat/combat.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "items/tile.hpp"
#include "map/map.hpp"
#include "map/mapcache.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <iterator>
	#include <limits>
	#include <optional>
	#include <vector>
#endif

namespace conditions {
	namespace {
		constexpr std::array clockwise {
			DIRECTION_NORTH, DIRECTION_NORTHEAST, DIRECTION_EAST, DIRECTION_SOUTHEAST,
			DIRECTION_SOUTH, DIRECTION_SOUTHWEST, DIRECTION_WEST, DIRECTION_NORTHWEST
		};
		constexpr std::array<int32_t, 4> pointDistances { 15, 9, 3, 1 };
		constexpr int32_t farthestFromPoint = 30;

		Direction nextClockwise(Direction direction) {
			const auto current = std::ranges::find(clockwise, direction);
			return current == clockwise.end() || std::next(current) == clockwise.end() ? clockwise.front() : *std::next(current);
		}

		bool isFree(const std::shared_ptr<Creature> &creature, Direction direction, MapCacheFloorCursor &cursor) {
			const auto tile = g_game().map.getTileWithFloorCursor(getNextPosition(direction, creature->getPosition()), cursor);
			if (!tile || tile->queryAdd(0, creature, 1, FLAG_PATHFINDING) != RETURNVALUE_NOERROR || tile->getTopVisibleCreature(creature)) {
				return false;
			}
			const auto field = tile->getFieldItem();
			return !field || (!field->isBlocking() && field->getDamage() == 0);
		}

		bool hasFreeNeighbor(const std::shared_ptr<Creature> &creature) {
			MapCacheFloorCursor cursor;
			return std::ranges::any_of(clockwise, [&](Direction direction) { return isFree(creature, direction, cursor); });
		}

		Direction randomFreeDirection(const std::shared_ptr<Creature> &creature) {
			MapCacheFloorCursor cursor;
			std::array<Direction, clockwise.size()> free {};
			int32_t count = 0;
			for (const Direction direction : clockwise) {
				if (isFree(creature, direction, cursor)) {
					free[static_cast<size_t>(count++)] = direction;
				}
			}
			return count == 0 ? DIRECTION_NONE : free[static_cast<size_t>(uniform_random(0, count - 1))];
		}

		// The first direction. The row is the side of the caster from north to south, and the column from west to east. No
		// direction means that the caster is in the same place.
		constexpr std::array<std::array<Direction, 3>, 3> escapes { {
			{ DIRECTION_EAST, DIRECTION_SOUTH, DIRECTION_SOUTH },
			{ DIRECTION_EAST, DIRECTION_NONE, DIRECTION_WEST },
			{ DIRECTION_NORTH, DIRECTION_NORTH, DIRECTION_WEST },
		} };

		// 0 when the caster is before the creature in the axis, 1 when it is in the same line and 2 when it is after.
		size_t sideOf(int32_t caster, int32_t creature) {
			if (caster == creature) {
				return 1;
			}
			return caster < creature ? 0 : 2;
		}

		Direction directionAwayFrom(const Position &caster, const std::shared_ptr<Creature> &creature) {
			const Position &position = creature->getPosition();
			const Direction direction = escapes[sideOf(caster.y, position.y)][sideOf(caster.x, position.x)];
			return direction != DIRECTION_NONE ? direction : randomFreeDirection(creature);
		}

		uint16_t coordinate(int32_t value) {
			return static_cast<uint16_t>(std::clamp<int32_t>(value, 0, std::numeric_limits<uint16_t>::max()));
		}

		// The point to run away from. It is behind the creature.
		Position pointBehind(const Position &position, Direction direction, int32_t distance) {
			const Position ahead = getNextPosition(direction, position);
			return {
				coordinate(position.x + (position.x - ahead.x) * distance),
				coordinate(position.y + (position.y - ahead.y) * distance),
				position.z
			};
		}

		// The path starts after this execution, and the fear can end before that.
		void scheduleWalk(const std::shared_ptr<Player> &player, std::vector<Direction> path) {
			g_dispatcher().addEvent(
				[playerId = player->getID(), path = std::move(path)] { FearEffect::walk(playerId, path); },
				"FearEffect::tick"
			);
		}
	}

	bool FearEffect::start(const EffectContext &context) {
		m_direction = context.player() ? directionAwayFrom(m_caster, context.creature()) : DIRECTION_NONE;
		return true;
	}

	Clock FearEffect::tick(const EffectContext &context, uint32_t) {
		const auto player = context.player();
		if (!player || player->getWalkSize() >= 2 || !hasFreeNeighbor(player)) {
			return Clock::Runs;
		}
		if (m_direction == DIRECTION_NONE) {
			m_direction = directionAwayFrom(m_caster, player);
		}
		if (m_direction == DIRECTION_NONE) {
			return Clock::Runs;
		}

		std::vector<Direction> path;
		for (size_t turn = 0; turn < clockwise.size(); ++turn) {
			bool alreadyThere = false;
			for (const int32_t distance : pointDistances) {
				path.clear();
				const bool found = player->getPathTo(pointBehind(player->getPosition(), m_direction, distance), path, 0, farthestFromPoint);
				if (found && !path.empty()) {
					scheduleWalk(player, std::move(path));
					return Clock::Runs;
				}
				alreadyThere = found;
			}
			m_direction = nextClockwise(m_direction);
			// The player is on the best tile for this direction, and waits there until the next execution.
			if (alreadyThere) {
				scheduleWalk(player, {});
				return Clock::Runs;
			}
		}
		return Clock::Runs;
	}

	void FearEffect::walk(uint32_t playerId, const std::vector<Direction> &path) {
		// It does not ask hasCondition, which says no while the time between two conditions of this type did not pass.
		const auto player = g_game().getPlayerByID(playerId);
		if (player && !player->getConditionsByType(CONDITION_FEARED).empty()) {
			g_game().forcePlayerAutoWalk(playerId, path);
		}
	}

	void FearEffect::end(const EffectContext &context) {
		context.creature()->stopEventWalk();
		context.creature()->resetMovementState();
		if (const auto player = context.player()) {
			player->setImmuneFear();
		}
	}
} // namespace conditions
