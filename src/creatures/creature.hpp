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
#include "game/game_definitions.hpp"
#include "game/movement/position.hpp"
#include "items/thing.hpp"
#include "map/map_const.hpp"
#include "utils/utils_definitions.hpp"

class CreatureEvent;
class Condition;
class Map;
class Container;
class Player;
class Monster;
class Npc;
class Item;
class Tile;
class Zone;
class MonsterType;
class Cylinder;
class ItemType;

struct CreatureIcon;
struct Position;

enum CreatureType_t : uint8_t;
enum ZoneType_t : uint8_t;
enum CreatureEventType_t : uint8_t;

using ConditionList = std::list<std::shared_ptr<Condition>>;
using CreatureEventList = std::list<std::shared_ptr<CreatureEvent>>;

static constexpr uint8_t WALK_TARGET_NEARBY_EXTRA_COST = 2;
static constexpr uint8_t WALK_FLOOR_CHANGE_EXTRA_COST = 2;
static constexpr uint8_t WALK_DIAGONAL_EXTRA_COST = 3;
static constexpr int32_t EVENT_CREATURECOUNT = 10;
static constexpr int32_t EVENT_CREATURE_THINK_INTERVAL = 1000;
static constexpr int32_t EVENT_CHECK_CREATURE_INTERVAL = (EVENT_CREATURE_THINK_INTERVAL / EVENT_CREATURECOUNT);

class FrozenPathingConditionCall {
public:
	explicit FrozenPathingConditionCall(Position newTargetPos) :
		targetPos(newTargetPos) { }

	bool operator()(const Position &startPos, const Position &testPos, const FindPathParams &fpp, int32_t &bestMatchDist) const;

	bool isInRange(const Position &startPos, const Position &testPos, const FindPathParams &fpp) const;

	Position getTargetPos() const {
		return targetPos;
	}

private:
	Position targetPos;
};

//////////////////////////////////////////////////////////////////////
// Defines the Base class for all creatures and base functions which
// every creature has

class Creature : virtual public Thing, public SharedObject {
protected:
	Creature();

public:
	static constexpr double speedA = 857.36;
	static constexpr double speedB = 261.29;
	static constexpr double speedC = -4795.01;

	virtual ~Creature();

	// non-copyable
	Creature(const Creature &) = delete;
	Creature &operator=(const Creature &) = delete;

	std::shared_ptr<Creature> getCreature() final {
		return static_self_cast<Creature>();
	}
	std::shared_ptr<const Creature> getCreature() const final {
		return static_self_cast<Creature>();
	}
	std::shared_ptr<Player> getPlayer() override {
		return nullptr;
	}
	virtual std::shared_ptr<const Player> getPlayer() const {
		return nullptr;
	}
	/**
	 * @brief Returns a borrowed type view for immediate, non-owning use.
	 *
	 * Raw type accessors are intended for hotpath type checks and immediate
	 * dispatch while the caller already has a valid creature owner for the
	 * current synchronous scope. The returned pointer must not be stored,
	 * cached, captured by a lambda, exposed to Lua, or carried across
	 * dispatcher, scheduler, async, database, or network boundaries.
	 *
	 * Use the owning `getPlayer()`, `getNpc()`, `getMonster()`, or an audited
	 * stable identity re-resolve when the reference must outlive the current
	 * stack.
	 */
	virtual Player* getPlayerRaw() noexcept {
		return nullptr;
	}
	virtual const Player* getPlayerRaw() const noexcept {
		return nullptr;
	}
	virtual std::shared_ptr<Npc> getNpc() {
		return nullptr;
	}
	virtual std::shared_ptr<const Npc> getNpc() const {
		return nullptr;
	}
	/// @copydoc getPlayerRaw()
	virtual Npc* getNpcRaw() noexcept {
		return nullptr;
	}
	virtual const Npc* getNpcRaw() const noexcept {
		return nullptr;
	}
	virtual std::shared_ptr<Monster> getMonster() {
		return nullptr;
	}
	virtual std::shared_ptr<const Monster> getMonster() const {
		return nullptr;
	}
	/// @copydoc getPlayerRaw()
	virtual Monster* getMonsterRaw() noexcept {
		return nullptr;
	}
	virtual const Monster* getMonsterRaw() const noexcept {
		return nullptr;
	}

	virtual const std::string &getName() const = 0;
	// Real creature name, set on creature creation "createNpcType(typeName) and createMonsterType(typeName)"
	virtual const std::string &getTypeName() const = 0;
	virtual const std::string &getNameDescription() const = 0;

	virtual CreatureType_t getType() const = 0;

	virtual void setID() = 0;
	void setRemoved() {
		isInternalRemoved = true;
	}

	uint32_t getID() const {
		return id;
	}
	virtual void removeList() = 0;
	virtual void addList() = 0;

	virtual bool canSee(const Position &pos);
	virtual bool canSeeCreature(const std::shared_ptr<Creature> &creature) const;

	virtual RaceType_t getRace() const {
		return RACE_NONE;
	}
	virtual Skulls_t getSkull() const {
		return skull;
	}
	virtual Skulls_t getSkullClient(const std::shared_ptr<Creature> &creature) {
		return creature->getSkull();
	}
	void setSkull(Skulls_t newSkull);
	Direction getDirection() const {
		return direction;
	}
	void setDirection(Direction dir) {
		direction = dir;
	}

	bool isHealthHidden() const {
		return hiddenHealth;
	}
	void setHiddenHealth(bool b) {
		hiddenHealth = b;
	}

	bool isMoveLocked() const {
		return moveLocked;
	}
	void setMoveLocked(bool locked) {
		moveLocked = locked;
	}

	bool isDirectionLocked() const {
		return directionLocked;
	}

	void setDirectionLocked(bool locked) {
		directionLocked = locked;
	}

	int32_t getThrowRange() const final {
		return 1;
	}
	bool isPushable() override {
		return getWalkDelay() <= 0;
	}
	bool isRemoved() final {
		return isInternalRemoved;
	}
	virtual bool canSeeInvisibility() const {
		return false;
	}
	virtual bool isInGhostMode() const {
		return false;
	}

	int32_t getWalkSize();

	int32_t getWalkDelay(Direction dir = DIRECTION_NONE);
	int64_t getTimeSinceLastMove() const;

	/**
	 * @brief Controls how the first queued walk step is scheduled.
	 *
	 * RespectDelay is the safe default for autonomous movement, follow
	 * recalculations, monsters, and NPCs. ImmediateWhenReady exists only for
	 * player-facing movement that must preserve responsive input when no walk
	 * delay is active.
	 *
	 * @warning Do not use ImmediateWhenReady for creature AI or follow paths
	 * unless the movement is intentionally player-controlled. That can
	 * reintroduce repeated instant reactions on one-tile path recalculations.
	 */
	enum class WalkStartPolicy : uint8_t {
		/// Honor the current walk delay or full step duration before walking.
		RespectDelay,
		/// Preserve legacy input responsiveness by requesting the first step
		/// immediately when walking is ready.
		ImmediateWhenReady,
	};

	/**
	 * @brief Calculates the dispatcher delay for the next walk event.
	 *
	 * If getWalkDelay() still returns a positive delay, the start policy is
	 * ignored. ImmediateWhenReady may only shorten the first delay when the
	 * creature is already allowed to walk.
	 *
	 * @note Evaluate this inside addEventWalk() after checking eventWalk, so
	 * deferred safeCall() execution cannot reuse stale timing or schedule a
	 * duplicate event.
	 */
	int64_t getEventStepTicks(WalkStartPolicy startPolicy = WalkStartPolicy::RespectDelay);
	uint16_t getStepDuration(Direction dir = DIRECTION_NONE);
	virtual uint16_t getStepSpeed() const {
		return getSpeed();
	}
	uint16_t getSpeed() const;
	void setSpeed(int32_t varSpeedDelta);

	void setBaseSpeed(uint16_t newBaseSpeed) {
		baseSpeed = newBaseSpeed;
	}
	uint16_t getBaseSpeed() const {
		return baseSpeed;
	}

	int32_t getHealth() const {
		return health;
	}

	bool isAlive() const {
		return !isLifeless();
	}

	bool isLifeless() const {
		return health <= 0;
	}

	virtual int32_t getMaxHealth() const {
		return healthMax;
	}
	uint32_t getMana() const {
		return mana;
	}
	virtual uint32_t getMaxMana() const {
		return mana;
	}

	uint32_t getManaShield() const {
		return manaShield;
	}

	void setManaShield(uint32_t value) {
		manaShield = value;
	}

	uint32_t getMaxManaShield() const {
		return maxManaShield;
	}

	void setMaxManaShield(uint32_t value) {
		maxManaShield = value;
	}

	int32_t getBuff(int32_t buff) {
		return varBuffs[buff];
	}

	int32_t getBuff(int32_t buff) const {
		return varBuffs[buff];
	}

	void setBuff(buffs_t buff, int32_t modifier) {
		varBuffs[buff] += modifier;
	}

	void resetBuff(buffs_t buff) {
		varBuffs[buff] = 100;
	}

	virtual std::vector<CreatureIcon> getIcons() const {
		std::vector<CreatureIcon> icons;
		icons.reserve(creatureIcons.size());
		for (const auto &[_, icon] : creatureIcons) {
			if (icon.isSet()) {
				icons.push_back(icon);
			}
		}
		return icons;
	}

	virtual CreatureIcon getIcon(const std::string &key) const {
		if (!creatureIcons.contains(key)) {
			return CreatureIcon();
		}
		return creatureIcons.at(key);
	}

	bool hasIcon(const std::string &key) const {
		return creatureIcons.contains(key);
	}

	void setIcon(const std::string &key, CreatureIcon icon) {
		creatureIcons[key] = icon;
		iconChanged();
	}

	void removeIcon(const std::string &key) {
		creatureIcons.erase(key);
		iconChanged();
	}

	void clearIcons() {
		creatureIcons.clear();
		iconChanged();
	}

	void iconChanged();

	const Outfit_t getCurrentOutfit() const {
		return currentOutfit;
	}
	void setCurrentOutfit(Outfit_t outfit) {
		currentOutfit = outfit;
	}
	const Outfit_t getDefaultOutfit() const {
		return defaultOutfit;
	}
	void setDefaultOutfit(Outfit_t outfit) {
		defaultOutfit = outfit;
	}
	bool isWearingSupportOutfit() const {
		auto outfit = currentOutfit.lookType;
		return outfit == 75 || outfit == 266 || outfit == 302;
	}
	bool isInvisible() const;
	ZoneType_t getZoneType();

	std::unordered_set<std::shared_ptr<Zone>> getZones();

	// walk functions
	/**
	 * @brief Replaces the queued walk path and schedules its first event.
	 *
	 * @param listDir Directions to queue for walking.
	 * @param ignoreConditions Whether rooted and feared conditions are ignored.
	 * @param startPolicy First-step timing policy for this newly queued path.
	 *
	 * @note Player input paths may opt into ImmediateWhenReady. Follow,
	 * pathfinding, monster, and NPC movement should keep the default
	 * RespectDelay policy to avoid instant AI reactions.
	 */
	void startAutoWalk(const std::vector<Direction> &listDir, bool ignoreConditions = false, WalkStartPolicy startPolicy = WalkStartPolicy::RespectDelay);
	/**
	 * @brief Schedules the next walk event when no walk event is pending.
	 *
	 * @param startPolicy First-step timing policy for the pending path.
	 *
	 * @details The eventWalk guard is intentionally repeated inside safeCall()
	 * because safeCall() may defer execution to the dispatcher. Keep timing
	 * calculation in that callback so the pending-event state and walk delay are
	 * current.
	 */
	void addEventWalk(WalkStartPolicy startPolicy = WalkStartPolicy::RespectDelay);
	void stopEventWalk();
	void resetMovementState();

	void updateCreatureWalk() {
		goToFollowCreature_async();
	}
	void goToFollowCreature_async(std::function<void()> &&onComplete = nullptr);
	virtual void goToFollowCreature();

	// walk events
	virtual void onWalk(Direction &dir);
	virtual void onWalkAborted() { }
	virtual void onWalkComplete() { }

	// follow functions
	std::shared_ptr<Creature> getFollowCreature() const {
		return m_followCreature.lock();
	}
	virtual bool setFollowCreature(const std::shared_ptr<Creature> &creature);

	// follow events
	virtual void onFollowCreature(const std::shared_ptr<Creature> &) {
		/* empty */
	}
	virtual void onFollowCreatureComplete(const std::shared_ptr<Creature> &) {
		/* empty */
	}

	// combat functions
	std::shared_ptr<Creature> getAttackedCreature() const {
		return m_attackedCreature.lock();
	}
	virtual bool setAttackedCreature(const std::shared_ptr<Creature> &creature);

	/**
	 * @brief Mitigates damage inflicted on a creature.
	 *
	 * Used to mitigate the damage inflicted on a creature during combat.
	 *
	 * @note If the server is running in dev mode, this function will also log details about the mitigation process.
	 *
	 * @param creature Reference to the creature that is receiving the damage.
	 * @param combatType Type of combat that is inflicting the damage. Note that mana drain and life drain are not mitigated.
	 * @param blockType Reference to the block type, which may be modified to BLOCK_ARMOR if the damage is reduced to 0.
	 * @param damage Reference to the amount of damage inflicted, which will be reduced by the creature's mitigation factor.
	 */
	void mitigateDamage(const CombatType_t &combatType, BlockType_t &blockType, int32_t &damage) const;
	virtual BlockType_t blockHit(const std::shared_ptr<Creature> &attacker, const CombatType_t &combatType, int32_t &damage, bool checkDefense = false, bool checkArmor = false, bool field = false, bool applyElementalPierce = true);

	void applyAbsorbDamageModifications(const std::shared_ptr<Creature> &attacker, int32_t &damage, CombatType_t combatType, bool applyElementalPierce = true) const;

	bool setMaster(const std::shared_ptr<Creature> &newMaster, bool reloadCreature = false);

	void removeMaster() {
		if (getMaster()) {
			m_master.reset();
		}
	}

	bool isSummon() const {
		return !m_master.expired();
	}

	/**
	 * hasBeenSummoned doesn't guarantee master still exists
	 */
	bool hasBeenSummoned() const {
		return summoned;
	}
	std::shared_ptr<Creature> getMaster() const {
		return m_master.lock();
	}

	const auto &getSummons() const {
		return m_summons;
	}

	virtual int32_t getArmor() const {
		return 0;
	}
	virtual float getMitigation() const {
		return 0;
	}
	virtual int32_t getDefense(bool = false) const {
		return 0;
	}
	virtual float getAttackFactor() const {
		return 1.0f;
	}
	virtual float getDefenseFactor(bool = false) const {
		return 1.0f;
	}

	virtual uint8_t getSpeechBubble() const {
		return SPEECHBUBBLE_NONE;
	}

	bool addCondition(const std::shared_ptr<Condition> &condition, bool attackerPlayer = false);
	bool addCombatCondition(const std::shared_ptr<Condition> &condition, bool attackerPlayer = false);
	void removeCondition(ConditionType_t conditionType, ConditionId_t conditionId, bool force = false);
	void removeCondition(ConditionType_t type);
	void removeCondition(const std::shared_ptr<Condition> &condition);
	void removeCombatCondition(ConditionType_t type);
	std::shared_ptr<Condition> getCondition(ConditionType_t type) const;
	std::shared_ptr<Condition> getCondition(ConditionType_t type, ConditionId_t conditionId, uint32_t subId = 0) const;
	std::vector<std::shared_ptr<Condition>> getCleansableConditions() const;
	std::vector<std::shared_ptr<Condition>> getConditionsByType(ConditionType_t type) const;
	void executeConditions(uint32_t interval);
	bool hasCondition(ConditionType_t type, uint32_t subId = 0) const;

	virtual bool isImmune([[maybe_unused]] CombatType_t type) const {
		return false;
	}
	virtual bool isImmune([[maybe_unused]] ConditionType_t type) const {
		return false;
	}
	virtual bool isSuppress([[maybe_unused]] ConditionType_t type, [[maybe_unused]] bool attackerPlayer) const {
		return false;
	};

	virtual bool isAttackable() const {
		return true;
	}
	virtual Faction_t getFaction() const {
		return FACTION_DEFAULT;
	}

	virtual void changeHealth(int32_t healthChange, bool sendHealthChange = true);
	virtual void changeMana(int32_t manaChange);

	void gainHealth(const std::shared_ptr<Creature> &attacker, int32_t healthGain);
	virtual void drainHealth(const std::shared_ptr<Creature> &attacker, int32_t damage);
	virtual void drainMana(const std::shared_ptr<Creature> &attacker, int32_t manaLoss, int32_t creditedDamage = -1);

	virtual bool challengeCreature(const std::shared_ptr<Creature> &, [[maybe_unused]] int targetChangeCooldown) {
		return false;
	}

	void onDeath();
	virtual uint64_t getGainedExperience(const std::shared_ptr<Creature> &attacker) const;
	void addDamagePoints(const std::shared_ptr<Creature> &attacker, int32_t damagePoints);
	bool hasBeenAttacked(uint32_t attackerId);

	// combat event functions
	virtual void onAddCondition(ConditionType_t type);
	virtual void onAddCombatCondition(ConditionType_t type);
	virtual void onEndCondition(ConditionType_t type);
	void onTickCondition(ConditionType_t type, bool &bRemove);
	virtual void onCombatRemoveCondition(const std::shared_ptr<Condition> &condition);
	virtual void onAttackedCreature(const std::shared_ptr<Creature> &) { }
	virtual void onAttacked();
	virtual void onAttackedCreatureDrainHealth(const std::shared_ptr<Creature> &target, int32_t points);
	virtual void onTargetCreatureGainHealth(const std::shared_ptr<Creature> &, int32_t) { }
	void onAttackedCreatureKilled(const std::shared_ptr<Creature> &target);
	/**
	 * @deprecated -- This is here to trigger the deprecated onKill events in lua
	 */
	bool deprecatedOnKilledCreature(const std::shared_ptr<Creature> &target, bool lastHit);
	virtual bool onKilledPlayer([[maybe_unused]] const std::shared_ptr<Player> &target, [[maybe_unused]] bool lastHit) {
		return false;
	};
	virtual bool onKilledMonster([[maybe_unused]] const std::shared_ptr<Monster> &target) {
		return false;
	};
	virtual void onGainExperience(uint64_t gainExp, const std::shared_ptr<Creature> &target);
	virtual void onAttackedCreatureBlockHit(const BlockType_t &) { }
	virtual void onBlockHit() { }
	virtual void onTakeDamage(const std::shared_ptr<Creature> &, int32_t) { }
	virtual void onChangeZone(ZoneType_t zone);
	virtual void onAttackedCreatureChangeZone(ZoneType_t zone);
	virtual void onIdleStatus();

	virtual LightInfo getCreatureLight() const;
	virtual void setNormalCreatureLight();
	void setCreatureLight(LightInfo lightInfo);

	virtual void onThink(uint32_t interval);

	void checkCreatureAttack(bool now = false);

	void onAttacking(uint32_t interval);
	virtual void onCreatureWalk();
	virtual bool getNextStep(Direction &dir, uint32_t &flags);

	virtual void turnToCreature(const std::shared_ptr<Creature> &creature);

	void onAddTileItem(const std::shared_ptr<Tile> & /*tile*/, const Position & /*pos*/) const { }
	virtual void onUpdateTileItem(const std::shared_ptr<Tile> &tile, const Position &pos, const std::shared_ptr<Item> &oldItem, const ItemType &oldType, const std::shared_ptr<Item> &newItem, const ItemType &newType) { }
	virtual void onRemoveTileItem(const std::shared_ptr<Tile> &tile, const Position &pos, const ItemType &iType, const std::shared_ptr<Item> &item) { }

	virtual void onCreatureAppear(const std::shared_ptr<Creature> &creature, bool isLogin);
	virtual void onRemoveCreature(const std::shared_ptr<Creature> &creature, bool isLogout);

	/**
	 * @brief Check if the summon can move/spawn and if the familiar can teleport to the master
	 *
	 * @param newPos New position to teleport
	 * @param teleportSummon Can teleport normal summon? Default value is "false"
	 * @return true
	 * @return false
	 */
	void checkSummonMove(const Position &newPos, bool teleportSummon = false);
	virtual void onCreatureMove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Tile> &newTile, const Position &newPos, const std::shared_ptr<Tile> &oldTile, const Position &oldPos, bool teleport);

	virtual void onAttackedCreatureDisappear(bool) { }
	virtual void onFollowCreatureDisappear(bool) { }

	virtual void onCreatureSay(const std::shared_ptr<Creature> &, SpeakClasses, const std::string &) { }

	virtual void onPlacedCreature() { }

	virtual bool getCombatValues(int32_t &, int32_t &) {
		return false;
	}

	size_t getSummonCount() const {
		return m_summons.size();
	}

	/**
	 * @brief Check if the "summons" list is empty
	 *
	 * @return true = not empty
	 * @return false = empty
	 */
	bool hasSummons() const {
		if (!m_summons.empty()) {
			return true;
		}
		return false;
	}

	void setDropLoot(bool newLootDrop) {
		this->lootDrop = newLootDrop;
	}
	void setSkillLoss(bool newSkillLoss) {
		this->skillLoss = newSkillLoss;
	}
	void setUseDefense(bool useDefense) {
		canUseDefense = useDefense;
	}

	// creature script events
	bool registerCreatureEvent(const std::string &name);
	bool unregisterCreatureEvent(const std::string &name);

	std::shared_ptr<Cylinder> getParent() final;

	void setParent(std::weak_ptr<Cylinder> cylinder) final;

	const Position &getPosition() final {
		return position;
	}

	const Position &getPosition() const final {
		return position;
	}

	std::shared_ptr<Tile> getTile() final {
		return m_tile.lock();
	}

	std::shared_ptr<Tile> getTile() const final {
		return m_tile.lock();
	}

	const Position &getLastPosition() const {
		return lastPosition;
	}
	void setLastPosition(Position newLastPos) {
		lastPosition = newLastPos;
	}

	static bool canSee(const Position &myPos, const Position &pos, int32_t viewRangeX, int32_t viewRangeY);

	double getDamageRatio(const std::shared_ptr<Creature> &attacker) const;

	bool getPathTo(const Position &targetPos, std::vector<Direction> &dirList, const FindPathParams &fpp);
	bool getPathTo(const Position &targetPos, std::vector<Direction> &dirList, int32_t minTargetDist, int32_t maxTargetDist, bool fullPathSearch = true, bool clearSight = true, int32_t maxSearchDist = 7);

	struct CountBlock_t {
		int32_t total;
		int64_t ticks;
	};
	using CountMap = std::map<uint32_t, CountBlock_t>;
	CountMap getDamageMap() const {
		return damageMap;
	}
	void setWheelOfDestinyDrainBodyDebuff(uint8_t value) {
		wheelOfDestinyDrainBodyDebuff = value;
	}
	uint8_t getWheelOfDestinyDrainBodyDebuff() const {
		return wheelOfDestinyDrainBodyDebuff;
	}

	/**
	 * @brief Retrieves the reflection percentage for a given combat type.
	 *
	 * @param combatType The combat type.
	 * @param useCharges Indicates whether charges should be considered.
	 * @return The reflection percentage for the specified combat type.
	 */
	virtual double_t getReflectPercent(CombatType_t combatType, bool useCharges = false) const;

	/**
	 * @brief Retrieves the flat reflection value for a given combat type.
	 *
	 * @param combatType The combat type.
	 * @param useCharges Indicates whether charges should be considered.
	 * @return The flat reflection value for the specified combat type.
	 */
	virtual int32_t getReflectFlat(CombatType_t combatType, bool useCharges = false) const;

	/**
	 * @brief Sets the reflection percentage for a given combat type.
	 *
	 * @param combatType The combat type.
	 * @param value The reflection percentage value.
	 */
	virtual void setReflectPercent(CombatType_t combatType, int32_t value);

	/**
	 * @brief Sets the flat reflection value for a given combat type.
	 *
	 * @param combatType The combat type.
	 * @param value The flat reflection value.
	 */
	virtual void setReflectFlat(CombatType_t combatType, int32_t value);

	/**
	 * @brief Retrieves the flat absorption value for a given combat type.
	 *
	 * @param combat The combat type.
	 * @return The flat absorption value for the specified combat type.
	 */
	int32_t getAbsorbFlat(CombatType_t combat) const;

	/**
	 * @brief Sets the flat absorption value for a given combat type.
	 *
	 * @param combat The combat type.
	 * @param value The flat absorption value.
	 */
	void setAbsorbFlat(CombatType_t combat, int32_t value);

	/**
	 * @brief Retrieves the absorption percentage for a given combat type.
	 *
	 * @param combat The combat type.
	 * @return The absorption percentage for the specified combat type.
	 */
	int32_t getAbsorbPercent(CombatType_t combat) const;

	/**
	 * @brief Sets the absorption percentage for a given combat type.
	 *
	 * @param combat The combat type.
	 * @param value The absorption percentage value.
	 */
	void setAbsorbPercent(CombatType_t combat, int32_t value);

	/**
	 * @brief Retrieves the increase percentage for a given combat type.
	 *
	 * @param combat The combat type.
	 * @return The increase percentage for the specified combat type.
	 */
	int32_t getIncreasePercent(CombatType_t combat) const;

	/**
	 * @brief Sets the increase percentage for a given combat type.
	 *
	 * @param combat The combat type.
	 * @param value The increase percentage value.
	 */
	void setIncreasePercent(CombatType_t combat, int32_t value);

	/**
	 * @brief Retrieves the charm percent modifier for the creature.
	 *
	 * @return The charm percent modifier for the creature.
	 */
	int8_t getCharmChanceModifier() const {
		return charmChanceModifier;
	}

	/**
	 * @brief Sets the charm percent modifier for the creature.
	 *
	 * @param value The charm percent modifier value.
	 */
	void setCharmChanceModifier(int8_t value) {
		charmChanceModifier = value;
	}
	std::string getShader() const {
		return shader;
	}
	void setShader(const std::string_view shaderName) {
		shader = shaderName;
	}
	void attachEffectById(uint16_t id);
	void detachEffectById(uint16_t id);
	std::vector<uint16_t> getAttachedEffectList() const {
		return attachedEffectList;
	}

	void setCombatDamage(const CombatDamage &damage);
	CombatDamage getCombatDamage() const;

	virtual bool isDead() const {
		return false;
	}

protected:
	enum FlagAsyncClass_t : uint8_t {
		AsyncTaskRunning = 1 << 0,
		UpdateTargetList = 1 << 1,
		UpdateIdleStatus = 1 << 2,
		Pathfinder = 1 << 3,
		OnThink = 1 << 4,
		TargetRanking = 1 << 5,
		CombatIntention = 1 << 6,
	};

	virtual bool isPlayerVisibleForScheduling() {
		return true;
	}
	void promoteWalkEventToPlayerVisibleLane();

	Position position;

	CountMap damageMap;

	std::vector<std::shared_ptr<Creature>> m_summons;
	CreatureEventList eventsList;
	ConditionList conditions;
	/**
	 * Derived cache for quick "no condition of this type exists" checks.
	 *
	 * The conditions list remains the source of truth. Any direct mutation of
	 * that list must update this cache in the same scope.
	 */
	std::array<uint16_t, ConditionType_t::CONDITION_COUNT> conditionTypeCounts {};

	static constexpr size_t getConditionTypeIndex(ConditionType_t type) noexcept {
		return static_cast<size_t>(type);
	}

	bool hasTrackedConditionType(ConditionType_t type) const noexcept {
		const auto index = getConditionTypeIndex(type);
		return index < conditionTypeCounts.size() && conditionTypeCounts[index] > 0;
	}

	void trackAddedCondition(ConditionType_t type) noexcept {
		const auto index = getConditionTypeIndex(type);
		if (index < conditionTypeCounts.size()) {
			++conditionTypeCounts[index];
		}
	}

	void trackRemovedCondition(ConditionType_t type) noexcept {
		const auto index = getConditionTypeIndex(type);
		if (index < conditionTypeCounts.size() && conditionTypeCounts[index] > 0) {
			--conditionTypeCounts[index];
		}
	}

	std::vector<Direction> listWalkDir;

	std::weak_ptr<Tile> m_tile;
	std::weak_ptr<Creature> m_attackedCreature;
	std::weak_ptr<Creature> m_master;
	std::weak_ptr<Creature> m_followCreature;

	/**
	 * We need to persist if this creature is summon or not because when we
	 * increment the bestiary count, the master might be gone before we can
	 * check if this summon has a master and mistakenly count it kill.
	 *
	 * @see BestiaryOnKill
	 * @see Monster::death()
	 */
	bool summoned = false;

	uint64_t lastStep = 0;
	uint32_t id = 0;
	uint32_t scriptEventsBitField = 0;
	uint32_t eventWalk = 0;
	uint32_t walkUpdateTicks = 0;
	uint32_t lastHitCreatureId = 0;
	uint32_t blockCount = 0;
	uint32_t blockTicks = 0;
	uint32_t lastStepCost = 1;
	uint16_t baseSpeed = 110;
	uint32_t mana = 0;
	int32_t varSpeed = 0;
	int32_t health = 1000;
	int32_t healthMax = 1000;

	uint32_t manaShield = 0;
	uint32_t maxManaShield = 0;
	std::array<int32_t, BUFF_LAST + 1> varBuffs = { 100, 100, 100, 100, 100, 100, 100 };

	std::array<int32_t, COMBAT_COUNT> reflectPercent = { 0 };
	std::array<int32_t, COMBAT_COUNT> reflectFlat = { 0 };

	std::array<int32_t, COMBAT_COUNT> absorbPercent = { 0 };
	std::array<int32_t, COMBAT_COUNT> increasePercent = { 0 };
	std::array<int32_t, COMBAT_COUNT> absorbFlat = { 0 };

	Outfit_t currentOutfit;
	Outfit_t defaultOutfit;

	Position lastPosition;
	LightInfo internalLight;

	Direction direction = DIRECTION_SOUTH;
	Skulls_t skull = SKULL_NONE;

	std::atomic_bool creatureCheck = false;
	std::atomic_bool inCheckCreaturesVector = false;

	bool isInternalRemoved = false;
	bool isUpdatingPath = false;
	bool skillLoss = true;
	bool lootDrop = true;
	bool cancelNextWalk = false;
	bool forceUpdateFollowPath = false;
	bool hiddenHealth = false;
	bool floorChange = false;
	bool canUseDefense = true;
	bool moveLocked = false;
	bool directionLocked = false;
	bool hasFollowPath = false;
	bool checkingWalkCreature = false;
	int8_t charmChanceModifier = 0;

	uint8_t wheelOfDestinyDrainBodyDebuff = 0;

	// use map here instead of phmap to keep the keys in a predictable order
	std::map<std::string, CreatureIcon> creatureIcons = {};

	// creature script events
	bool hasEventRegistered(CreatureEventType_t event) const;
	CreatureEventList getCreatureEvents(CreatureEventType_t type) const;

	void onCreatureDisappear(const std::shared_ptr<Creature> &creature, bool isLogout);
	virtual void doAttacking(uint32_t) { }
	virtual bool hasExtraSwing() {
		return false;
	}

	virtual uint64_t getLostExperience() const {
		return 0;
	}
	virtual void dropLoot(const std::shared_ptr<Container> &, const std::shared_ptr<Creature> &) { }
	virtual uint16_t getLookCorpse() const {
		return 0;
	}
	virtual void getPathSearchParams(const std::shared_ptr<Creature> &, FindPathParams &fpp);
	virtual void death(const std::shared_ptr<Creature> &) { }
	virtual bool dropCorpse(const std::shared_ptr<Creature> &lastHitCreature, const std::shared_ptr<Creature> &mostDamageCreature, bool lastHitUnjustified, bool mostDamageUnjustified);
	virtual std::shared_ptr<Item> getCorpse(const std::shared_ptr<Creature> &lastHitCreature, const std::shared_ptr<Creature> &mostDamageCreature);

	friend class Game;
	friend class Map;
	friend class CreatureFunctions;

	/**
	 * Queues creature work for asynchronous execution.
	 *
	 * The callable may run after the current stack has returned. It must not
	 * capture borrowed raw pointers or references to gameplay objects unless
	 * another captured owner or stable handle explicitly covers that lifetime.
	 */
	template <typename AsyncTask>
	void addAsyncTask(AsyncTask &&fnc) {
		asyncTasks.emplace_back(std::forward<AsyncTask>(fnc));
		if (!m_isExecutingAsyncTasks && !hasAsyncTaskFlag(AsyncTaskRunning)) {
			sendAsyncTasks();
		}
	}

	bool hasAsyncTaskFlag(FlagAsyncClass_t prop) const {
		return (m_flagAsyncTask & prop);
	}

	void setAsyncTaskFlag(FlagAsyncClass_t taskFlag, bool v) {
		if (v) {
			const bool isAsyncTaskAlreadyScheduled = hasAsyncTaskFlag(AsyncTaskRunning);
			m_flagAsyncTask |= taskFlag;
			if (m_isExecutingAsyncTasks && taskFlag != AsyncTaskRunning) {
				m_deferredAsyncTaskFlags |= taskFlag;
				return;
			}
			if (!isAsyncTaskAlreadyScheduled) {
				sendAsyncTasks();
			}
		} else {
			m_flagAsyncTask &= ~taskFlag;
			if (m_isExecutingAsyncTasks) {
				m_deferredAsyncTaskFlags &= ~taskFlag;
			}
		}
	}

	virtual void onExecuteAsyncTasks() {};

	/**
	 * Runs an action immediately or defers it back to the dispatcher.
	 *
	 * Deferred execution is guarded by a weak self reference. The action must
	 * not capture borrowed raw pointers from the caller's stack; use strong
	 * ownership, weak ownership, or an audited stable identity for anything that
	 * must survive the async boundary.
	 *
	 * @return true when the action ran immediately or was admitted for deferred
	 * execution; false when the creature is removed or dispatcher admission fails.
	 */
	bool safeCall(std::function<void(void)> &&action) const;

private:
	bool canFollowMaster() const;
	bool isLostSummon();
	/**
	 * Queues this creature in a bounded set of shared async buckets.
	 *
	 * The queue stores only weak references. `AsyncTaskRunning` remains the
	 * per-creature guard that prevents duplicate entries while a batch is
	 * pending or executing.
	 */
	static void enqueueAsyncTask(std::weak_ptr<Creature> self, uint32_t creatureId, bool playerVisible);
	static void processAsyncTaskBucket(size_t bucketIndex, bool playerVisible);
	static void rollbackAsyncTaskBucket(size_t bucketIndex, bool playerVisible);
	void executeAsyncTasks();
	void sendAsyncTasks();
	void handleLostSummon(bool teleportSummons);

	std::vector<std::function<void()>> asyncTasks;

	struct {
		uint16_t groundSpeed { 0 };
		uint16_t calculatedStepSpeed { 1 };
		uint16_t duration { 0 };

		bool needRecache() const {
			return duration == 0;
		}
		void recache() {
			duration = 0;
		}
	} walk;

	void updateCalculatedStepSpeed() {
		const auto stepSpeed = getStepSpeed();
		walk.calculatedStepSpeed = 1;
		if (stepSpeed > -Creature::speedB) {
			const auto formula = std::floor((Creature::speedA * std::log(stepSpeed + Creature::speedB) + Creature::speedC) + .5);
			walk.calculatedStepSpeed = static_cast<uint16_t>(std::max(formula, 1.));
		}

		walk.recache();
	}

	uint8_t m_flagAsyncTask = 0;
	// Flags set while executeAsyncTasks is processing a local task snapshot.
	uint8_t m_deferredAsyncTaskFlags = 0;
	// True only while new async work must be deferred to a follow-up batch.
	bool m_isExecutingAsyncTasks = false;
	CombatDamage m_combatDamage;
	std::vector<uint16_t> attachedEffectList;
	std::string shader;
};
