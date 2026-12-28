/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/feared.hpp"

#include "creatures/combat/combat.hpp"
#include "creatures/players/player.hpp"
#include "enums/player_icons.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "map/map.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <iterator>
#endif

/**
 *  ConditionFeared
 */
bool ConditionFeared::isStuck(const std::shared_ptr<Creature> &creature, Position pos) const {
	MapCacheFloorCursor floorCursor;
	return std::ranges::all_of(m_directionsVector, [&](Direction dir) {
		return !canWalkTo(creature, pos, dir, floorCursor);
	});
}

bool ConditionFeared::getRandomDirection(const std::shared_ptr<Creature> &creature, Position pos) {
	static std::vector<Direction> directions {
		DIRECTION_NORTH,
		DIRECTION_NORTHEAST,
		DIRECTION_EAST,
		DIRECTION_SOUTHEAST,
		DIRECTION_SOUTH,
		DIRECTION_SOUTHWEST,
		DIRECTION_WEST,
		DIRECTION_NORTHWEST
	};

	std::ranges::shuffle(directions, getRandomGenerator());

	MapCacheFloorCursor floorCursor;
	auto it = std::ranges::find_if(directions, [&](Direction dir) {
		return canWalkTo(creature, pos, dir, floorCursor);
	});

	if (it != directions.end()) {
		this->fleeIndx = static_cast<uint8_t>(*it);
		return true;
	}

	return false;
}

bool ConditionFeared::canWalkTo(const std::shared_ptr<Creature> &creature, Position pos, Direction moveDirection) const {
	MapCacheFloorCursor floorCursor;
	return canWalkTo(creature, pos, moveDirection, floorCursor);
}

bool ConditionFeared::canWalkTo(const std::shared_ptr<Creature> &creature, Position pos, Direction moveDirection, MapCacheFloorCursor &floorCursor) const {
	pos = getNextPosition(moveDirection, pos);
	if (!creature) {
		g_logger().error("[{}] creature is nullptr", __FUNCTION__);
		return false;
	}

	auto tile = g_game().map.getTileWithFloorCursor(pos, floorCursor);
	if (tile && tile->getTopVisibleCreature(creature) == nullptr && tile->queryAdd(0, creature, 1, FLAG_PATHFINDING) == RETURNVALUE_NOERROR) {
		const auto &field = tile->getFieldItem();
		if (field && !field->isBlocking() && field->getDamage() != 0) {
			return false;
		}
		return true;
	}

	return false;
}

bool ConditionFeared::getFleeDirection(const std::shared_ptr<Creature> &creature) {
	Position creaturePos = creature->getPosition();

	int_fast32_t offx = Position::getOffsetX(creaturePos, fleeingFromPos);
	int_fast32_t offy = Position::getOffsetY(creaturePos, fleeingFromPos);

	// Discover where the monster is
	if (offx == 0 && offy == 0) {
		/*
		 *	Monster is on the same SQM of the player
		 *	Flee to Anywhere
		 */
		g_logger().debug("[ConditionsFeared::getFleeDirection] Monster is on top of player, flee randomly. {} {}", offx, offy);
		return getRandomDirection(creature, creaturePos);
	} else if (offx >= 1 && offy <= 0) {
		/*
		 *	Monster is on SW Region
		 *	Flee to N(0), NE(1) and E(2)
		 */
		g_logger().debug("[ConditionsFeared::getFleeDirection] Monster is on the SW region, flee to N, NE or E. {} {}", offx, offy);

		if (offy == 0) {
			this->fleeIndx = 2; // Starts at East
		} else {
			this->fleeIndx = 0; // Starts at North
		}

		return true;
	} else if (offx >= 0 && offy >= 1) {
		/*
		 *	Monster is on NW Region
		 *	Flee to E(2), SE(3) and S(4)
		 */
		g_logger().debug("[ConditionsFeared::getFleeDirection] Monster is on the NW region, flee to E, SE or S. {} {}", offx, offy);

		if (offx == 0) {
			this->fleeIndx = 4; // Starts at South
		} else {
			this->fleeIndx = 2; // Starts at East
		}

		return true;
	} else if (offx <= -1 && offy >= 0) {
		/*
		 *	Monster is on NE Region
		 *	Flee to S(4), SW(5) and W(6)
		 */
		g_logger().debug("[ConditionsFeared::getFleeDirection] Monster is on the NE region, flee to S, SW or W. {} {}", offx, offy);

		if (offy == 0) {
			this->fleeIndx = 6; // Starts at West
		} else {
			this->fleeIndx = 4; // Starts at South
		}

		return true;
	} else if (offx <= 0 && offy <= -1) {
		/*
		 *	Monster is on SE
		 *	Flee to W(6), NW(7) and N(0)
		 */
		g_logger().debug("[ConditionsFeared::getFleeDirection] Monster is on the SE region, flee to W, NW or N. {} {}", offx, offy);

		if (offx == 0) {
			this->fleeIndx = 0; // Starts at North
		} else {
			this->fleeIndx = 6; // Starts at West
		}

		return true;
	}

	g_logger().debug("[ConditionsFeared::getFleeDirection] Something went wrong. {} {}", offx, offy);
	return false;
}

bool ConditionFeared::getFleePath(const std::shared_ptr<Creature> &creature, const Position &pos, std::vector<Direction> &dirList) {
	const std::vector<uint8_t> walkSize { 15, 9, 3, 1 };
	bool found = false;
	std::ptrdiff_t found_size = 0;
	Position futurePos = pos;

	do {
		for (uint8_t wsize : walkSize) {
			g_logger().debug("[{}] Checking on index {} with walkSize of {}", __FUNCTION__, fleeIndx, wsize);

			if (fleeIndx == 8) { // Reset index if at the end of the loop
				fleeIndx = 0;
			}

			if (isStuck(creature, pos)) { // Check if it is possible to walk to any direction
				g_logger().debug("[{}] Can't walk to anywhere", __FUNCTION__);
				return false;
			}

			futurePos = pos; // Reset position to be the same as creature

			// The path leads to the tile farthest from futurePos, so it lies wsize tiles opposite the way fled.
			const Position step = getNextPosition(m_directionsVector[fleeIndx], pos);
			futurePos.x += (pos.x - step.x) * wsize;
			futurePos.y += (pos.y - step.y) * wsize;
			g_logger().debug("[{}] Trying to flee away from {} [{}]", __FUNCTION__, futurePos.toString(), wsize);

			found = creature->getPathTo(futurePos, dirList, 0, 30);
			found_size = std::distance(dirList.begin(), dirList.end());

			if (found && found_size > 0) {
				break;
			}
		}

		if (!found || found_size == 0) {
			this->fleeIndx += 1;
		}
	} while (!found && found_size == 0);

	g_logger().debug("[{}] Found Available path to {} with {} steps", __FUNCTION__, futurePos.toString(), found_size);
	return true;
}

bool ConditionFeared::setPositionParam(ConditionParam_t param, const Position &pos) {
	if (param == CONDITION_PARAM_CASTER_POSITION) {
		this->fleeingFromPos = pos;
		return true;
	}
	return false;
}

ConditionFeared::ConditionFeared(ConditionId_t intiId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId) :
	Condition(intiId, initType, initTicks, initBuff, initSubId) { }

bool ConditionFeared::startCondition(std::shared_ptr<Creature> creature) {
	g_logger().debug("[ConditionFeared::executeCondition] Condition started for {}", creature->getName());
	getFleeDirection(creature);
	g_logger().debug("[ConditionFeared::executeCondition] Flee from {}", fleeingFromPos.toString());
	return Condition::startCondition(creature);
}

bool ConditionFeared::executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) {
	Position currentPos = creature->getPosition();
	std::vector<Direction> listDir;

	g_logger().debug("[ConditionFeared::executeCondition] Executing condition, current position is {}", currentPos.toString());

	if (creature->getWalkSize() < 2) {
		if (fleeIndx == 99) {
			getFleeDirection(creature);
		}

		if (getFleePath(creature, currentPos, listDir)) {
			g_dispatcher().addEvent(
				[id = creature->getID(), listDir] {
					g_game().forcePlayerAutoWalk(id, listDir);
				},
				__FUNCTION__
			);

			g_logger().debug("[ConditionFeared::executeCondition] Walking Scheduled");
		}
	}

	return Condition::executeCondition(creature, interval);
}

void ConditionFeared::endCondition(std::shared_ptr<Creature> creature) {
	creature->stopEventWalk();
	creature->resetMovementState();
	/*
	 * After a player is feared there's a 10 seconds before they can can feared again.
	 */
	const auto &player = creature->getPlayer();
	if (player) {
		player->setImmuneFear();
	}
}

void ConditionFeared::addCondition(std::shared_ptr<Creature>, const std::shared_ptr<Condition> addCondition) {
	if (updateCondition(addCondition)) {
		setTicks(addCondition->getTicks());
	}
}

std::unordered_set<PlayerIcon> ConditionFeared::getIcons() const {
	auto icons = Condition::getIcons();

	icons.insert(PlayerIcon::Feared);
	return icons;
}

std::shared_ptr<Condition> ConditionFeared::clone() const {
	return std::make_shared<ConditionFeared>(*this);
}
