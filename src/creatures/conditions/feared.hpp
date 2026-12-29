/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/condition.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <vector>
#endif

struct MapCacheFloorCursor;

class ConditionFeared final : public CloneableCondition<ConditionFeared> {
public:
	using CloneableCondition::CloneableCondition;

	bool startCondition(std::shared_ptr<Creature> creature) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) override;
	std::unordered_set<PlayerIcon> getIcons() const override;

	bool setPositionParam(ConditionParam_t param, const Position &pos) override;

private:
	friend class ConditionFearedTest;

	bool canWalkTo(const std::shared_ptr<Creature> &creature, Position pos, Direction moveDirection, MapCacheFloorCursor &floorCursor) const;
	bool getFleeDirection(const std::shared_ptr<Creature> &creature);
	bool getFleePath(const std::shared_ptr<Creature> &creature, const Position &pos, std::vector<Direction> &dirList);
	bool getRandomDirection(const std::shared_ptr<Creature> &creature, Position pos);
	bool isStuck(const std::shared_ptr<Creature> &creature, Position pos) const;

	std::vector<Direction> m_directionsVector {
		DIRECTION_NORTH,
		DIRECTION_NORTHEAST,
		DIRECTION_EAST,
		DIRECTION_SOUTHEAST,
		DIRECTION_SOUTH,
		DIRECTION_SOUTHWEST,
		DIRECTION_WEST,
		DIRECTION_NORTHWEST
	};

	Position fleeingFromPos; // Caster Position
	uint8_t fleeIndx = 99;
};
