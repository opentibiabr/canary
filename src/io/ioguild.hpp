/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <unordered_map>
	#include <vector>
#endif

class Guild;
using GuildWarVector = std::vector<uint32_t>;
using GuildWarLists = std::unordered_map<uint32_t, GuildWarVector>;

class IOGuild {
public:
	static std::shared_ptr<Guild> loadGuild(uint32_t guildId);
	static void saveGuild(const std::shared_ptr<Guild> &guild);
	static uint32_t getGuildIdByName(const std::string &name);
	static void getWarList(uint32_t guildId, GuildWarVector &guildWarVector);
	// Reads the enemies of every guild with an active war. Returns false, with the lists untouched, when the query fails.
	static bool loadWarLists(GuildWarLists &warLists);
	// Every list of enemies is sorted and without repeated guilds, so two lists can be compared.
	static void addEnemy(GuildWarVector &guildWarVector, uint32_t enemyGuildId);
};
