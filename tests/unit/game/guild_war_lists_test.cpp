/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "creatures/players/grouping/guild.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "io/ioguild.hpp"
#include "items/item.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/in_memory_logger.hpp"

class GuildWarListsTest : public ::testing::Test {
protected:
	void SetUp() override {
		m_previousContainer = DI::getTestContainer();
		InMemoryLogger::install(m_injector);
		DI::setTestContainer(&m_injector);

		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The player creates an inbox, which needs an item type.
			items.emplace_back();
		}
	}

	void TearDown() override {
		for (const auto &player : m_players) {
			m_game.removePlayer(player);
			player->setGuild(nullptr);
		}
		m_players.clear();
		Item::items.getItems().resize(m_originalItemCount);
		DI::setTestContainer(m_previousContainer);
	}

	static std::shared_ptr<Guild> createGuild(uint32_t id) {
		auto guild = std::make_shared<Guild>(id, fmt::format("Guild {}", id));
		guild->addRank(id, "Member", 1);
		return guild;
	}

	std::shared_ptr<Player> createPlayer(uint32_t guid, const std::shared_ptr<Guild> &guild) {
		const auto player = std::make_shared<Player>();
		player->setName(fmt::format("Player {}", guid));
		player->setGUID(guid);
		player->setID();
		player->setGuild(guild);
		m_game.addPlayer(player);
		m_players.push_back(player);
		return player;
	}

	Game &game() {
		return m_game;
	}

private:
	Game m_game;
	di::extension::injector<> m_injector {};
	di::extension::injector<>* m_previousContainer = nullptr;
	std::vector<std::shared_ptr<Player>> m_players;
	std::size_t m_originalItemCount = 0;
};

TEST_F(GuildWarListsTest, EnemiesAreSortedAndNotRepeated) {
	GuildWarVector enemies;
	for (const uint32_t enemy : { 9U, 3U, 9U, 5U, 3U }) {
		IOGuild::addEnemy(enemies, enemy);
	}
	EXPECT_EQ(enemies, (GuildWarVector { 3, 5, 9 }));
}

TEST_F(GuildWarListsTest, AWarStartsAndEndsForOnlinePlayers) {
	const auto red = createPlayer(1, createGuild(1));
	const auto blue = createPlayer(2, createGuild(2));
	const auto other = createPlayer(3, createGuild(3));
	const auto loner = createPlayer(4, nullptr);
	EXPECT_FALSE(red->isInWar(blue));
	EXPECT_EQ(red->getGuildEmblem(blue), GUILDEMBLEM_OTHER);

	game().setGuildWarLists({ { 1, { 2 } }, { 2, { 1 } } });
	EXPECT_TRUE(red->isInWar(blue));
	EXPECT_TRUE(blue->isInWar(red));
	EXPECT_EQ(red->getGuildEmblem(blue), GUILDEMBLEM_ENEMY);
	EXPECT_EQ(red->getGuildEmblem(red), GUILDEMBLEM_ALLY);
	EXPECT_EQ(other->getGuildEmblem(blue), GUILDEMBLEM_NEUTRAL);
	EXPECT_TRUE(other->getGuildWarVector().empty());
	EXPECT_TRUE(loner->getGuildWarVector().empty());

	game().setGuildWarLists({});
	EXPECT_FALSE(red->isInWar(blue));
	EXPECT_TRUE(blue->getGuildWarVector().empty());
	EXPECT_EQ(red->getGuildEmblem(blue), GUILDEMBLEM_OTHER);
}

TEST_F(GuildWarListsTest, TheEndOfOneWarKeepsTheOthers) {
	const auto red = createPlayer(1, createGuild(1));
	const auto blue = createPlayer(2, createGuild(2));
	const auto green = createPlayer(3, createGuild(3));
	game().setGuildWarLists({ { 1, { 2, 3 } }, { 2, { 1 } }, { 3, { 1 } } });
	EXPECT_TRUE(red->isInWar(blue));

	game().setGuildWarLists({ { 1, { 3 } }, { 3, { 1 } } });
	EXPECT_FALSE(red->isInWar(blue));
	EXPECT_TRUE(red->isInWar(green));
}

TEST_F(GuildWarListsTest, APlayerOfAnotherGuildGetsTheWarsOfTheNewGuild) {
	const auto blueGuild = createGuild(2);
	const auto red = createPlayer(1, createGuild(1));
	const auto player = createPlayer(2, createGuild(3));
	const GuildWarLists warLists { { 1, { 2 } }, { 2, { 1 } } };
	game().setGuildWarLists(warLists);
	EXPECT_FALSE(red->isInWar(player));

	player->setGuild(blueGuild);
	game().setGuildWarLists(warLists);
	EXPECT_TRUE(red->isInWar(player));
}
