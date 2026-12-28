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

class ConditionFeared final : public Condition {
public:
	ConditionFeared() = default;
	ConditionFeared(ConditionId_t intiId, ConditionType_t initType, int32_t initTicks, bool initBuff, uint32_t initSubId);

	bool startCondition(std::shared_ptr<Creature> creature) override;
	bool executeCondition(const std::shared_ptr<Creature> &creature, int32_t interval) override;
	void endCondition(std::shared_ptr<Creature> creature) override;
	void addCondition(std::shared_ptr<Creature> creature, std::shared_ptr<Condition> condition) override;
	std::unordered_set<PlayerIcon> getIcons() const override;

	std::shared_ptr<Condition> clone() const override;

	bool setPositionParam(ConditionParam_t param, const Position &pos) override;

private:
	bool canWalkTo(const std::shared_ptr<Creature> &creature, Position pos, Direction moveDirection) const;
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
