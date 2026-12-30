/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
	#include <string>
#endif

#include "creatures/npcs/npc.hpp"
#include "creatures/npcs/npcs.hpp"
#include "items/items_definitions.hpp"
#include "lua/scripts/luascript.hpp"

namespace {
	std::shared_ptr<NpcType> filledType(Npcs &npcs, const std::string &name) {
		const auto type = npcs.getNpcType(name, true);
		type->info.shopItemVector.emplace_back();
		type->info.voiceVector.push_back({ "Hello", false });
		type->info.soundVector.emplace_back();
		return type;
	}
}

// The NPCs in the world share the registered types, so the scripts must fill the same ones again.
TEST(NpcsReloadTest, AScriptThatRunsAgainGetsTheSameTypeWithTheDefaultSettings) {
	Npcs npcs;
	const auto type = filledType(npcs, "Talila");
	type->info.currencyId = 22721;
	type->info.scripts.insert("OldEvent");

	npcs.startScriptReload();
	EXPECT_EQ(type, npcs.getNpcType("Talila", true));
	EXPECT_TRUE(type->info.shopItemVector.empty());
	EXPECT_TRUE(type->info.voiceVector.empty());
	EXPECT_TRUE(type->info.soundVector.empty());
	EXPECT_TRUE(type->info.scripts.empty());
	EXPECT_EQ(ITEM_GOLD_COIN, type->info.currencyId);

	// Asking for the type once more in the same reload keeps what the script added
	type->info.shopItemVector.emplace_back();
	npcs.getNpcType("Talila", true);
	npcs.finishScriptReload();
	EXPECT_EQ(1u, type->info.shopItemVector.size());
}

// The script may add the shop before the currency: until the reload ends, a block does not set a price.
TEST(NpcsReloadTest, ATypeInTheWorldWaitsForTheEndOfTheReload) {
	Npcs npcs;
	const auto type = npcs.getNpcType("Talila", true);
	type->placedInWorld = true;

	npcs.startScriptReload();
	npcs.getNpcType("Talila", true);
	EXPECT_FALSE(type->placedInWorld);

	npcs.finishScriptReload();
	EXPECT_TRUE(type->placedInWorld);
}

// The type of a hireling is created when it is placed, and no script creates it again on a reload.
TEST(NpcsReloadTest, ATypeThatNoScriptCreatesAgainStaysAsItIs) {
	Npcs npcs;
	const auto type = filledType(npcs, "Hireling Bob");

	npcs.startScriptReload();
	npcs.finishScriptReload();

	EXPECT_EQ(type, npcs.getNpcType("Hireling Bob", true));
	EXPECT_EQ(1u, type->info.shopItemVector.size());
	EXPECT_EQ(1u, type->info.voiceVector.size());
	EXPECT_EQ(1u, type->info.soundVector.size());
}
