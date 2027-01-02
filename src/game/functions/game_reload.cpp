/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "game/functions/game_reload.hpp"

#include "config/configmanager.hpp"
#include "creatures/appearance/mounts/mounts.hpp"
#include "creatures/appearance/outfit/outfit.hpp"
#include "creatures/interactions/chat/chat.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/npcs/npcs.hpp"
#include "creatures/players/grouping/familiars.hpp"
#include "creatures/players/imbuements/imbuements.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "world/world_runtime.hpp"
#include "world/world_behaviors.hpp"
#include "game/zones/zone.hpp"
#include "io/io_wheel.hpp"
#include "lib/di/container.hpp"
#include "lua/modules/modules.hpp"
#include "lua/scripts/lua_environment.hpp"
#include "lua/scripts/scripts.hpp"
#include "creatures/players/vocations/vocation.hpp"

#ifdef FEATURE_EXTENSIONS
	#include "extensions/extensions.hpp"
#endif

GameReload::GameReload() = default;
GameReload::~GameReload() = default;

GameReload &GameReload::getInstance() {
	return inject<GameReload>();
}

bool GameReload::init(Reload_t reloadTypes) {
	switch (reloadTypes) {
		case Reload_t::RELOAD_TYPE_ALL:
			return reloadAll();
		case Reload_t::RELOAD_TYPE_CHAT:
			return reloadChat();
		case Reload_t::RELOAD_TYPE_CONFIG:
			return reloadConfig();
		case Reload_t::RELOAD_TYPE_EVENTS:
			return reloadEvents();
		case Reload_t::RELOAD_TYPE_MODULES:
			return reloadModules();
		case Reload_t::RELOAD_TYPE_OUTFITS:
			return reloadOutfits();
		case Reload_t::RELOAD_TYPE_MOUNTS:
			return reloadMounts();
		case Reload_t::RELOAD_TYPE_FAMILIARS:
			return reloadFamiliars();
		case Reload_t::RELOAD_TYPE_IMBUEMENTS:
			return reloadImbuements();
		case Reload_t::RELOAD_TYPE_VOCATIONS:
			return reloadVocations();
		case Reload_t::RELOAD_TYPE_CORE:
			return reloadCore();
		case Reload_t::RELOAD_TYPE_GROUPS:
			return reloadGroups();
		case Reload_t::RELOAD_TYPE_SCRIPTS:
			return reloadScripts();
		case Reload_t::RELOAD_TYPE_ITEMS:
			return reloadItems();
		case Reload_t::RELOAD_TYPE_MONSTERS:
			return reloadMonsters();
		case Reload_t::RELOAD_TYPE_NPCS:
			return reloadNpcs();
		case Reload_t::RELOAD_TYPE_RAIDS:
			return reloadRaids();
		default:
			return false;
	}
}

uint8_t GameReload::getReloadNumber(Reload_t reloadTypes) {
	return magic_enum::enum_integer(reloadTypes);
}

// Helper function for logging reload status
void logReloadStatus(const std::string &name, bool result) {
	if (result) {
		g_logger().info("Reloaded: {}", name);
	} else {
		g_logger().error("Failed to reload: {}", name);
	}
}

/*
 * From here down have the private members functions
 * These should only be used within the class itself
 * If it is necessary to call elsewhere, seriously think about creating a function that calls this
 * Changing this to public may cause some unexpected behavior or bug
 */
bool GameReload::reloadAll() {
	std::vector<bool> reloadResults;
	reloadResults.reserve(magic_enum::enum_count<Reload_t>());

	for (auto value : magic_enum::enum_values<Reload_t>()) {
		if (value == Reload_t::RELOAD_TYPE_EVENTS) {
			// The same work as RELOAD_TYPE_SCRIPTS, which is also in this list.
			continue;
		}
		const auto name = magic_enum::enum_name(value);
		g_logger().info("Reloading: {}", name);
		if (value != Reload_t::RELOAD_TYPE_ALL) {
			reloadResults.push_back(init(value));
		}
	}

	return std::ranges::any_of(reloadResults, [](bool result) { return result; });
}

bool GameReload::reloadChat() {
	const bool result = g_chat().load();
	logReloadStatus("Chat", result);
	return result;
}

bool GameReload::reloadConfig() {
	const bool result = g_configManager().reload();
	if (result) {
		for (const auto &[playerId, player] : g_game().getPlayers()) {
			(void)playerId;
			player->sendSpellDataModifications();
		}
	}
	logReloadStatus("Config", result);
	return result;
}

bool GameReload::reloadEvents() {
	// The event callbacks can be in any script, so they are reloaded with all of them.
	return reloadScripts();
}

bool GameReload::reloadModules() {
	const bool result = g_modules().reload();
	logReloadStatus("Modules", result);
	return result;
}

bool GameReload::reloadOutfits() {
	const bool result = Outfits::getInstance().reload();
	logReloadStatus("Outfits", result);
	return result;
}

bool GameReload::reloadMounts() {
	const bool result = g_game().mounts->reload();
	logReloadStatus("Mounts", result);
	return result;
}

bool GameReload::reloadFamiliars() {
	const bool result = Familiars::getInstance().reload();
	logReloadStatus("Familiars", result);
	return result;
}

bool GameReload::reloadImbuements() {
	const bool result = g_imbuements().reload();
	logReloadStatus("Imbuements", result);
	return result;
}

bool GameReload::reloadVocations() {
	const bool result = g_vocations().reload();
	reloadScripts();
	logReloadStatus("Vocations", result);
	return result;
}

bool GameReload::reloadCore() {
	const auto &coreFolder = g_configManager().getString(CORE_DIRECTORY);
	const bool coreLoaded = g_luaEnvironment().loadFile(coreFolder + "/core.lua", "core.lua") == 0;

	if (coreLoaded) {
		const bool scriptsLoaded = g_scripts().loadScripts(coreFolder + "/scripts/lib", true, false);
		if (scriptsLoaded) {
			return true;
		}
	}

	logReloadStatus("Core", false);
	return false;
}

bool GameReload::reloadGroups() {
	const bool result = g_game().groups.reload();
	logReloadStatus("Groups", result);
	return result;
}

bool GameReload::reloadScripts() {
	g_scripts().clearAllScripts();
	Zone::clearZones();

	const auto &datapackFolder = g_configManager().getString(DATA_DIRECTORY);
	const auto &coreFolder = g_configManager().getString(CORE_DIRECTORY);

	const bool coreLibrariesLoaded = g_scripts().loadScripts(coreFolder + "/scripts/lib", true, false);
	const bool datapackScriptsLoaded = g_scripts().loadScripts(datapackFolder + "/scripts", false, true);
	const bool coreScriptsLoaded = g_scripts().loadScripts(coreFolder + "/scripts", false, true);

	// The spells are new objects, without what the wheel gives to them. It comes before the items, which send the costs to the players.
	g_game().getIOWheel()->initializeGlobalData(true);

	// It should come last, after everything else has been cleaned up.
	// The core libraries were just loaded, and loading them again would register their events twice.
	const bool monstersLoaded = loadMonsters();
	logReloadStatus("Monsters", monstersLoaded);
	const bool npcsLoaded = reloadNpcs();
	const bool itemsLoaded = reloadItems();
	bool extensionsLoaded = true;
#ifdef FEATURE_EXTENSIONS
	// After the registries above are rebuilt, as at startup, so what an extension script registers is kept.
	extensionsLoaded = g_extensions().loadScripts(true);
#endif
	const bool worldLoaded = g_game().worldLayers().behaviors().load();
	const bool loaded = coreLibrariesLoaded && datapackScriptsLoaded && coreScriptsLoaded && monstersLoaded && npcsLoaded && itemsLoaded && extensionsLoaded && worldLoaded;
	logReloadStatus("Scripts", loaded);
	return loaded;
}

bool GameReload::reloadItems() {
	const bool result = Item::items.reload();
	// Items::reload keeps the registered prices; registering again adds what the
	// shops sell now, such as an item that did not exist when the NPC was placed.
	g_game().registerNpcGlobalPrices();
	g_game().map.invalidateNavigationEpoch();
	if (result) {
		for (const auto &[playerId, player] : g_game().getPlayers()) {
			(void)playerId;
			player->sendSpellDataModifications();
		}
	}
	logReloadStatus("Items", result);
	return result;
}

bool GameReload::reloadMonsters() {
	const auto &coreFolder = g_configManager().getString(CORE_DIRECTORY);
	const bool coreLibrariesLoaded = g_scripts().loadScripts(coreFolder + "/scripts/lib", true, false);
	const bool loaded = loadMonsters() && coreLibrariesLoaded;
	logReloadStatus("Monsters", loaded);
	return loaded;
}

bool GameReload::loadMonsters() {
	g_monsters().clear();
	const auto &datapackFolder = g_configManager().getString(DATA_DIRECTORY);
	return g_scripts().loadScripts(datapackFolder + "/monster", false, true);
}

bool GameReload::reloadNpcs() {
	const bool result = g_npcs().reload();
	logReloadStatus("NPCs", result);
	return result;
}

bool GameReload::reloadRaids() {
	const bool result = g_game().raids.reload() && g_game().raids.startup();
	logReloadStatus("Raids", result);
	return result;
}
