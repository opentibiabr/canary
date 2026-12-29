/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/players/player.hpp"
#include "injection_fixture.hpp"
#include "io/functions/iologindata_save_player.hpp"

class SavePlayerSystemsTest : public ::testing::Test {
protected:
	static std::shared_ptr<Player> createPlayerWithSavedSystems() {
		auto player = std::make_shared<Player>();
		player->setGUID(901);

		const auto spells = player->kv()->scoped("spells");
		spells->set("active-stances", ValueWrapper(ArrayType { ValueWrapper(275) }));
		spells->set("virtue", 2);
		spells->set("harmony", 3);
		return player;
	}

private:
	InjectionFixture fixture_ {};
};

TEST_F(SavePlayerSystemsTest, KeepsSavedValuesOfOfflinePlayer) {
	const auto player = createPlayerWithSavedSystems();
	ASSERT_TRUE(player->isOffline());

	IOLoginDataSave::savePlayerSystems(player);

	const auto spells = player->kv()->scoped("spells");
	EXPECT_TRUE(spells->get("active-stances").has_value());
	EXPECT_TRUE(spells->get("virtue").has_value());
	EXPECT_TRUE(spells->get("harmony").has_value());
}

TEST_F(SavePlayerSystemsTest, ClearsValuesThatOnlinePlayerNoLongerHas) {
	const auto player = createPlayerWithSavedSystems();
	player->setID();
	ASSERT_FALSE(player->isOffline());

	IOLoginDataSave::savePlayerSystems(player);

	const auto spells = player->kv()->scoped("spells");
	EXPECT_FALSE(spells->get("active-stances").has_value());
	EXPECT_FALSE(spells->get("virtue").has_value());
	EXPECT_FALSE(spells->get("harmony").has_value());
}
