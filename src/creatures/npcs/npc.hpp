/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creature.hpp"

enum Direction : uint8_t;
enum NpcsEvent_t : uint8_t;
struct Position;
class NpcType;
class Player;
class Tile;
class Creature;
class Game;
class SpawnNpc;
class BatchUpdate;

class Npc final : public Creature {
public:
	static std::shared_ptr<Npc> createNpc(const std::string &name);
	static int32_t despawnRange;
	static int32_t despawnRadius;

	explicit Npc(const std::shared_ptr<NpcType> &npcType);
	Npc() = default;

	// Singleton - ensures we don't accidentally copy it
	Npc(const Npc &) = delete;
	void operator=(const std::shared_ptr<Npc> &) = delete;

	std::shared_ptr<Npc> getNpc() override;
	std::shared_ptr<const Npc> getNpc() const override;
	Npc* getNpcRaw() noexcept override {
		return this;
	}
	const Npc* getNpcRaw() const noexcept override {
		return this;
	}

	/**
	 * Assigns a process-local monotonic NPC runtime ID.
	 *
	 * NPC IDs are not reused during normal runtime, so short delayed dispatcher
	 * follow-up work may carry the ID and re-resolve through `Game` instead of
	 * keeping an extra strong reference alive. Long-lived storage still needs an
	 * explicit ownership or handle contract.
	 */
	void setID() override;

	void removeList() override;
	void addList() override;

	const std::string &getName() const override;
	// Real npc name, set on npc creation "createNpcType(typeName)"
	const std::string &getTypeName() const override;
	const std::string &getNameDescription() const override;
	std::string getDescription(int32_t) override;

	void setName(std::string newName) const;

	[[nodiscard]] const std::string &getLowerName() const;

	CreatureType_t getType() const override;

	[[nodiscard]] const Position &getMasterPos() const;
	void setMasterPos(Position pos);

	uint8_t getSpeechBubble() const override;
	void setSpeechBubble(const uint8_t bubble) const;

	uint16_t getCurrency() const;
	void setCurrency(uint16_t currency);
	// Registers this NPC's shop prices as global item prices again (see
	// NpcType::registerGlobalPrices), e.g. after items are reloaded.
	void registerGlobalPrices() const;

	const std::vector<ShopBlock> &getShopItemVector(uint32_t playerGUID) const;

	bool isPushable() override;

	bool isAttackable() const override;

	bool canInteract(const Position &pos, uint32_t range = 4);
	bool canSeeInvisibility() const override;
	RespawnType getRespawnType() const;
	void setSpawnNpc(const std::shared_ptr<SpawnNpc> &newSpawn);

	void setPlayerInteraction(uint32_t playerId, uint16_t topicId = 0);
	void removePlayerInteraction(const std::shared_ptr<Player> &player);
	void resetPlayerInteractions();

	bool isInteractingWithPlayer(uint32_t playerId);
	bool isPlayerInteractingOnTopic(uint32_t playerId, uint16_t topicId);

	void onCreatureAppear(const std::shared_ptr<Creature> &creature, bool isLogin) override;
	void onRemoveCreature(const std::shared_ptr<Creature> &creature, bool isLogout) override;
	void onCreatureMove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Tile> &newTile, const Position &newPos, const std::shared_ptr<Tile> &oldTile, const Position &oldPos, bool teleport) override;
	void onCreatureSay(const std::shared_ptr<Creature> &creature, SpeakClasses type, const std::string &text) override;
	void onThink(uint32_t interval) override;
	void onPlayerBuyItem(const std::shared_ptr<Player> &player, uint16_t itemid, uint8_t count, uint16_t amount, bool ignore, bool inBackpacks);
	void onPlayerSellAllLoot(const std::shared_ptr<Player> &player, bool ignore, uint64_t &totalPrice);
	struct SellItemContext {
		SellItemContext() = default;
		explicit SellItemContext(uint64_t &price, const std::shared_ptr<Container> &lootPouchIn = {}, BatchUpdate* batchUpdateIn = nullptr) :
			totalPrice(&price),
			lootPouch(lootPouchIn),
			batchUpdate(batchUpdateIn) { }

		uint64_t* totalPrice = nullptr;
		std::shared_ptr<Container> lootPouch {};
		BatchUpdate* batchUpdate = nullptr;
	};

	void onPlayerSellItem(const std::shared_ptr<Player> &player, uint16_t itemid, uint8_t count, uint32_t amount, bool ignore);
	void onPlayerSellItem(const std::shared_ptr<Player> &player, uint16_t itemid, uint8_t count, uint32_t amount, bool ignore, const SellItemContext &context);
	void onPlayerCheckItem(const std::shared_ptr<Player> &player, uint16_t itemid, uint8_t count);
	void onPlayerCloseChannel(const std::shared_ptr<Creature> &creature);
	void onPlacedCreature() override;

	bool canWalkTo(const Position &fromPos, Direction dir);
	bool getNextStep(Direction &nextDirection, uint32_t &flags) override;
	bool getRandomStep(Direction &moveDirection);

	void setNormalCreatureLight() override;

	bool isShopPlayer(uint32_t playerGUID) const;

	void addShopPlayer(uint32_t playerGUID, const std::vector<ShopBlock> &shopItems);
	void removeShopPlayer(uint32_t playerGUID);
	void closeAllShopWindows();

	static uint32_t npcAutoID;

	void onCreatureWalk() override;

private:
	/// Calls the function that the script of this NPC has for the event. The answer is true only when the script says that the server
	/// must not go on. Without a function, after an error and with too many nested calls it is false.
	template <typename... Args>
	bool callScript(NpcsEvent_t event, const Args &... args);

	void onThinkYell(uint32_t interval);
	void onThinkWalk(uint32_t interval);
	void onThinkSound(uint32_t interval);

	bool isInSpawnRange(const Position &pos) const;

	std::string strDescription;

	std::vector<uint32_t> playerInteractionsOrder;

	std::map<uint32_t, uint16_t> playerInteractions;

	std::unordered_map<uint32_t, std::vector<ShopBlock>> shopPlayers;

	std::shared_ptr<NpcType> npcType;
	std::weak_ptr<SpawnNpc> spawnNpc;

	uint8_t speechBubble {};

	uint32_t yellTicks = 0;
	uint32_t walkTicks = 0;
	uint32_t soundTicks = 0;

	bool ignoreHeight {};

	std::unordered_map<uint32_t, std::weak_ptr<Player>> playerSpectators;
	Position masterPos;

	friend class LuaScriptInterface;
	friend class Map;

	void onPlayerAppear(const std::shared_ptr<Player> &player);
	void onPlayerDisappear(const std::shared_ptr<Player> &player);
	void manageIdle();
	void handlePlayerMove(const std::shared_ptr<Player> &player, const Position &newPos);
	void loadPlayerSpectators();
};
