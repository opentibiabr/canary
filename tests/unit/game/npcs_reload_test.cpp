/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "creatures/npcs/npcs.hpp"

// The NPCs in the world share the registered types. A reload fills the same types again: if they left
// the registry, no new NPC could be created until the next restart.
TEST(NpcsReloadTest, TheTypesStayRegisteredWithoutTheirScriptLists) {
	Npcs npcs;
	const auto type = npcs.getNpcType("Talila", true);
	type->info.shopItemVector.emplace_back();
	type->info.voiceVector.push_back({ "Hello", false });
	type->info.soundVector.emplace_back();

	npcs.clearScriptLists();

	EXPECT_EQ(type, npcs.getNpcType("Talila"));
	EXPECT_TRUE(type->info.shopItemVector.empty());
	EXPECT_TRUE(type->info.voiceVector.empty());
	EXPECT_TRUE(type->info.soundVector.empty());
}
