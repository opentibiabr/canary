/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"
#include "creatures/conditions/effect_context.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "utils/tools.hpp"

class ConditionFearedTest : public ::testing::Test {
protected:
	void SetUp() override {
		auto &items = Item::items.getItems();
		originalItemsSize = items.size();
		if (items.empty()) {
			items.resize(1);
		}
	}

	void TearDown() override {
		Item::items.getItems().resize(originalItemsSize);
	}

	static std::shared_ptr<Tile> createWalkableTile(const Position &position) {
		const auto tile = g_game().map.getOrCreateTile(position, true);
		tile->setGround(std::make_shared<Item>(0));
		return tile;
	}

	// The first direction when the caster is on the same position, or DIRECTION_NONE when there is no way out.
	static Direction chooseRandomDirection(const std::shared_ptr<Player> &player) {
		const auto condition = Condition::create(CONDITION_FEARED, { .source = CONDITIONID_COMBAT, .duration = 5000 });
		conditions::FearEffect effect;
		effect.m_caster = player->getPosition();
		EXPECT_TRUE(effect.start(conditions::EffectContext(*condition, player, nullptr)));
		return effect.m_direction;
	}

private:
	size_t originalItemsSize = 0;
};

TEST_F(ConditionFearedTest, RandomDirectionIsTheWalkableOne) {
	Position position(2000, 2000, 7);
	for (const auto direction : { DIRECTION_NORTH, DIRECTION_EAST, DIRECTION_SOUTH, DIRECTION_WEST, DIRECTION_SOUTHWEST, DIRECTION_SOUTHEAST, DIRECTION_NORTHWEST, DIRECTION_NORTHEAST }) {
		SCOPED_TRACE(static_cast<int>(direction));
		position.x += 10;
		const auto player = std::make_shared<Player>();
		player->setGroup(std::make_shared<Group>());
		player->setParent(createWalkableTile(position));
		EXPECT_EQ(DIRECTION_NONE, chooseRandomDirection(player));

		const auto exit = createWalkableTile(getNextPosition(direction, position));
		EXPECT_EQ(direction, chooseRandomDirection(player));
		exit->setGround(nullptr);
	}
}
