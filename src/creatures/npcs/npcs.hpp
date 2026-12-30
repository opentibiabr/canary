/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"
#include "utils/utils_definitions.hpp"

class LuaScriptInterface;

class Shop {
public:
	Shop() = default;

	// non-copyable
	Shop(const Shop &) = delete;
	Shop &operator=(const Shop &) = delete;

	ShopBlock shopBlock;
};

class NpcType final : public SharedObject {
	struct NpcInfo {
		LuaScriptInterface* scriptInterface {};

		Outfit_t outfit = {};
		RespawnType respawnType = {};

		LightInfo light = {};

		uint8_t speechBubble = SPEECHBUBBLE_NORMAL;

		uint16_t currencyId = ITEM_GOLD_COIN;

		uint32_t yellChance = 0;
		uint32_t yellSpeedTicks = 0;
		uint32_t baseSpeed = 55;
		uint32_t walkInterval = 2000;

		int32_t creatureAppearEvent = -1;
		int32_t creatureDisappearEvent = -1;
		int32_t creatureMoveEvent = -1;
		int32_t creatureSayEvent = -1;
		int32_t thinkEvent = -1;
		int32_t playerCloseChannel = -1;
		int32_t playerBuyEvent = -1;
		int32_t playerSellEvent = -1;
		int32_t playerLookEvent = -1;

		int32_t health = 100;
		int32_t healthMax = 100;

		int32_t walkRadius = 10;

		bool canPushItems = false;
		bool canPushCreatures = false;
		bool pushable = false;
		bool floorChange = false;

		uint32_t soundChance = 0;
		uint32_t soundSpeedTicks = 0;
		std::vector<SoundEffect_t> soundVector;

		std::vector<voiceBlock_t> voiceVector;
		// We need to keep the order of scripts, so we use a set isntead of an unordered_set
		std::set<std::string> scripts;
		std::vector<ShopBlock> shopItemVector;

		NpcsEvent_t eventType = NPCS_EVENT_NONE;
	};

public:
	NpcType() = default;
	explicit NpcType(const std::string &initName);

	// non-copyable
	NpcType(const NpcType &) = delete;
	NpcType &operator=(const NpcType &) = delete;

	std::string name;
	std::string m_lowerName;
	std::string typeName;
	std::string nameDescription;
	NpcInfo info;

	void loadShop(const std::shared_ptr<NpcType> &npcType, ShopBlock shopBlock);
	// The gold shops of NPC types that are in the world set the global item
	// prices (ItemType buy/sell price, highest and lowest buy price). A type that
	// is only loaded or constructed (test NPCs, inactive events, an NPC whose
	// placement failed) sets nothing. Once a type is in the world its prices follow
	// its shop and currency: a shop block added on reload or a switch to gold
	// registers too. Registration only raises the highest prices and lowers the
	// lowest one, so running it again is harmless, and it never undoes a price: a
	// cheaper shop block on reload, a switch from gold to another currency or the
	// last NPC of the type leaving the world keep what was registered.
	void onPlacedInWorld();
	void setCurrency(uint16_t currencyId);
	void registerGlobalPrices() const;
	bool placedInWorld = false;

	bool loadCallback(LuaScriptInterface* scriptInterface);
	bool canSpawn(const Position &pos) const;
};

class Npcs {
public:
	Npcs() = default;
	// non-copyable
	Npcs(const Npcs &) = delete;
	Npcs &operator=(const Npcs &) = delete;

	static Npcs &getInstance();

	std::shared_ptr<NpcType> getNpcType(const std::string &name, bool create = false);

	// Registers again the prices of every loaded type that has been in the world
	// (NpcType::registerGlobalPrices), including types with no NPC left in it.
	void registerGlobalPrices() const;

	// Reset npcs informations on reload
	bool load(bool loadLibs = true, bool loadNpcs = true, bool reloading = false) const;
	bool reload();

	// Between these two, a script that creates a registered type again gets the
	// same type with the default settings, so nothing is repeated and what left the
	// script leaves the type. The prices of the types in the world are registered at
	// the end. A type that no script creates again, like the one of a hireling, stays
	// as it is.
	void startScriptReload();
	void finishScriptReload();

private:
	std::unique_ptr<LuaScriptInterface> scriptInterface;
	std::map<std::string, std::shared_ptr<NpcType>> npcs;
	std::set<std::string> typesToRefill;
	std::vector<std::shared_ptr<NpcType>> refilledTypesInWorld;
};

constexpr auto g_npcs = Npcs::getInstance;
