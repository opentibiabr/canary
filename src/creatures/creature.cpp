/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/creature.hpp"
#include "creatures/players/components/pvp/expert_pvp.hpp"

#include "config/configmanager.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/players/grouping/party.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "game/zones/zone.hpp"
#include "lib/metrics/metrics.hpp"
#include "lua/creature/creatureevent.hpp"
#include "map/spectators.hpp"
#include "creatures/players/player.hpp"
#include "server/network/protocol/protocolgame.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <cstddef>
	#include <deque>
	#include <mutex>
#endif

namespace {
	struct CreatureAsyncTaskBucket {
		std::mutex mutex;
		std::deque<std::weak_ptr<Creature>> creatures;
		bool scheduled = false;
	};

	std::array<CreatureAsyncTaskBucket, DISPATCHER_CREATURE_ASYNC_BUCKET_RESERVE> visibleCreatureAsyncTaskBuckets;
	std::array<CreatureAsyncTaskBucket, DISPATCHER_CREATURE_ASYNC_BUCKET_RESERVE> backgroundCreatureAsyncTaskBuckets;

	auto &getCreatureAsyncTaskBuckets(bool playerVisible) {
		return playerVisible ? visibleCreatureAsyncTaskBuckets : backgroundCreatureAsyncTaskBuckets;
	}

	DispatcherLane getCreatureAsyncTaskLane(bool playerVisible) {
		return playerVisible ? DispatcherLane::VisibleMonsterAI : DispatcherLane::MonsterAI;
	}

	size_t getCreatureAsyncTaskBucketIndex(uint32_t creatureId) noexcept {
		return creatureId % DISPATCHER_CREATURE_ASYNC_BUCKET_RESERVE;
	}
}

Creature::Creature() {
	Creature::onIdleStatus();
}

Creature::~Creature() {
	for (const auto &summon : m_summons) {
		summon->setAttackedCreature(nullptr);
		summon->removeMaster();
	}
}

bool Creature::canSee(const Position &myPos, const Position &pos, int32_t viewRangeX, int32_t viewRangeY) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (myPos.z <= MAP_INIT_SURFACE_LAYER) {
		// we are on ground level or above (7 -> 0)
		// view is from 7 -> 0
		if (pos.z > MAP_INIT_SURFACE_LAYER) {
			return false;
		}
	} else if (myPos.z >= MAP_INIT_SURFACE_LAYER + 1) {
		// we are underground (8 -> 15)
		// view is +/- 2 from the floor we stand on
		if (Position::getDistanceZ(myPos, pos) > MAP_LAYER_VIEW_LIMIT) {
			return false;
		}
	}

	const int_fast32_t offsetz = myPos.getZ() - pos.getZ();
	return (pos.getX() >= myPos.getX() - viewRangeX + offsetz) && (pos.getX() <= myPos.getX() + viewRangeX + offsetz)
		&& (pos.getY() >= myPos.getY() - viewRangeY + offsetz) && (pos.getY() <= myPos.getY() + viewRangeY + offsetz);
}

bool Creature::canSee(const Position &pos) {
	return canSee(getPosition(), pos, MAP_MAX_VIEW_PORT_X, MAP_MAX_VIEW_PORT_Y);
}

bool Creature::canSeeCreature(const std::shared_ptr<Creature> &creature) const {
	if (!canSeeInvisibility() && creature->isInvisible()) {
		return false;
	}
	return true;
}

void Creature::setSkull(Skulls_t newSkull) {
	skull = newSkull;
	g_game().updateCreatureSkull(static_self_cast<Creature>());
}

int64_t Creature::getTimeSinceLastMove() const {
	return lastStep ? OTSYS_TIME() - lastStep : std::numeric_limits<int64_t>::max();
}

int32_t Creature::getWalkDelay(Direction dir) {
	if (lastStep == 0) {
		return 0;
	}

	const int64_t ct = OTSYS_TIME();
	uint16_t stepDuration = getStepDuration(dir);
	if (dir == DIRECTION_NONE) {
		stepDuration *= lastStepCost;
	}

	return stepDuration - (ct - lastStep);
}

int32_t Creature::getWalkSize() {
	auto ret = std::distance(listWalkDir.begin(), listWalkDir.end());
	return static_cast<int32_t>(ret);
}

void Creature::onThink(uint32_t interval) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);

	const auto &followCreature = getFollowCreature();
	const auto &master = getMaster();
	if (followCreature && master != followCreature && !canSeeCreature(followCreature)) {
		onCreatureDisappear(followCreature, false);
	}

	const auto &attackedCreature = getAttackedCreature();
	if (attackedCreature && master != attackedCreature && !canSeeCreature(attackedCreature)) {
		onCreatureDisappear(attackedCreature, false);
	}

	blockTicks += interval;
	if (blockTicks >= 1000) {
		blockCount = std::min<uint32_t>(blockCount + 1, 2);
		blockTicks = 0;
	}

	if (followCreature) {
		walkUpdateTicks += interval;
		if (forceUpdateFollowPath || walkUpdateTicks >= 2000) {
			walkUpdateTicks = 0;
			forceUpdateFollowPath = false;
			isUpdatingPath = true;
		}
	}

	auto onThink = [self = getCreature(), interval] {
		// scripting event - onThink
		const auto &thinkEvents = self->getCreatureEvents(CREATURE_EVENT_THINK);
		for (const auto &creatureEventPtr : thinkEvents) {
			creatureEventPtr->executeOnThink(self->static_self_cast<Creature>(), interval);
		}
	};

	if (isUpdatingPath) {
		isUpdatingPath = false;
		goToFollowCreature_async(onThink);
		return;
	}

	onThink();
}

void Creature::checkCreatureAttack(bool now) {
	if (now) {
		if (isAlive()) {
			onAttacking(0);
		}
		return;
	}

	g_dispatcher().addEvent([self = std::weak_ptr<Creature>(getCreature())] {
		if (const auto &creature = self.lock()) {
			creature->checkCreatureAttack(true);
		} }, "Creature::checkCreatureAttack");
}

void Creature::onAttacking(uint32_t interval) {
	const auto &attackedCreature = getAttackedCreature();
	if (!attackedCreature) {
		return;
	}

	if (attackedCreature->getType() == CreatureType_t::CREATURETYPE_PLAYER) {
		const auto &player = attackedCreature->getPlayer();
		if (player && player->isDisconnected() && !player->isProtected()) {
			player->setProtection(true);
			player->setLoginProtection(30000);
		}
	}

	onAttacked();
	attackedCreature->onAttacked();

	if (g_game().isSightClear(getPosition(), attackedCreature->getPosition(), true)) {
		doAttacking(interval);
	}
}

void Creature::onIdleStatus() {
	if (getHealth() > 0) {
		damageMap.clear();
		lastHitCreatureId = 0;
	}
}

void Creature::onCreatureWalk() {
	if (checkingWalkCreature || isRemoved() || isDead()) {
		return;
	}

	checkingWalkCreature = true;

	metrics::method_latency measure(__METRICS_METHOD_NAME__);

	auto selfCreature = getCreature();

	auto walkTask = [self = std::weak_ptr<Creature>(selfCreature), this] {
		const auto &creatureEvent = self.lock();
		if (!creatureEvent) {
			return;
		}

		checkingWalkCreature = false;
		if (isRemoved()) {
			return;
		}

		if (getWalkDelay() <= 0) {
			Direction dir;
			uint32_t flags = FLAG_IGNOREFIELDDAMAGE;
			if (getNextStep(dir, flags)) {
				ReturnValue ret = g_game().internalMoveCreature(creatureEvent, dir, flags, true);
				if (ret != RETURNVALUE_NOERROR) {
					if (const auto &player = getPlayer()) {
						player->sendCancelMessage(ret);
						player->sendCancelWalk();
					}

					forceUpdateFollowPath = true;
				}
			} else {
				if (listWalkDir.empty()) {
					onWalkComplete();
				}

				stopEventWalk();
			}
		}

		if (cancelNextWalk) {
			listWalkDir.clear();
			onWalkAborted();
			cancelNextWalk = false;
		}

		if (eventWalk != 0) {
			eventWalk = 0;
			addEventWalk();
		}
	};

	const bool playerWalk = getPlayerRaw() != nullptr;
	const auto creatureWalkLane = isPlayerVisibleForScheduling() ? DispatcherLane::VisibleMonster : DispatcherLane::BackgroundMonster;
	const bool accepted = playerWalk
		? g_dispatcher().addWalkEvent(std::move(walkTask), 0, getID())
		: g_dispatcher().addCreatureWalkEvent(std::move(walkTask), creatureWalkLane);
	if (!accepted) {
		checkingWalkCreature = false;
		eventWalk = 0;
		if (playerWalk) {
			listWalkDir.clear();
			cancelNextWalk = false;
			onWalkAborted();
		} else {
			forceUpdateFollowPath = true;
		}
	}
}

void Creature::onWalk(Direction &dir) {
	if (hasCondition(CONDITION_DRUNK)) {
		uint32_t r = uniform_random(0, 60);
		if (r <= DIRECTION_DIAGONAL_MASK) {
			if (r < DIRECTION_DIAGONAL_MASK) {
				dir = static_cast<Direction>(r);
			}
			g_game().internalCreatureSay(static_self_cast<Creature>(), TALKTYPE_MONSTER_SAY, "Hicks!", false);
		}
	}
}

void Creature::resetMovementState() {
	listWalkDir.clear();
	cancelNextWalk = false;
	eventWalk = 0;
	if (const auto &player = getPlayer()) {
		player->sendCancelWalk();
		if (const auto &playerTile = player->getTile()) {
			player->sendUpdateTile(playerTile, player->getPosition());
		}
	}
}

bool Creature::getNextStep(Direction &dir, uint32_t &) {
	if (listWalkDir.empty()) {
		return false;
	}

	dir = listWalkDir.back();
	listWalkDir.pop_back();
	onWalk(dir);
	return true;
}

void Creature::startAutoWalk(const std::vector<Direction> &listDir, bool ignoreConditions /* = false*/, WalkStartPolicy startPolicy /* = WalkStartPolicy::RespectDelay*/) {
	listWalkDir.clear();

	if (!ignoreConditions && (hasCondition(CONDITION_ROOTED) || hasCondition(CONDITION_FEARED))) {
		return;
	}

	listWalkDir = { listDir.begin(), listDir.end() };

	if (listWalkDir.empty()) {
		return;
	}

	addEventWalk(startPolicy);
}

void Creature::addEventWalk(WalkStartPolicy startPolicy /* = WalkStartPolicy::RespectDelay*/) {
	cancelNextWalk = false;

	if (getStepSpeed() <= 0) {
		return;
	}

	if (eventWalk != 0) {
		return;
	}

	safeCall([this, startPolicy] {
		if (eventWalk != 0) {
			return;
		}

		const int64_t ticks = getEventStepTicks(startPolicy);
		if (ticks <= 0) {
			return;
		}

		if (ticks == 1) {
			onCreatureWalk();
		}

		const bool playerWalk = getPlayerRaw() != nullptr;
		const auto lane = playerWalk
			? DispatcherLane::PlayerWalk
			: (isPlayerVisibleForScheduling() ? DispatcherLane::VisibleMonster : DispatcherLane::BackgroundMonster);
		eventWalk = g_dispatcher().scheduleEvent(
			static_cast<uint32_t>(ticks), [self = std::weak_ptr<Creature>(getCreature())] {
				if (const auto &creature = self.lock()) {
					creature->onCreatureWalk();
				}
			},
			"Game::checkCreatureWalk", lane, playerWalk ? getID() : 0
		);
		if (eventWalk == 0 && !playerWalk) {
			forceUpdateFollowPath = true;
		}
	});
}

void Creature::stopEventWalk() {
	if (eventWalk != 0) {
		g_dispatcher().stopEvent(eventWalk);
		eventWalk = 0;
	}
}

void Creature::promoteWalkEventToPlayerVisibleLane() {
	(void)safeCall([this] {
		if (eventWalk == 0 || checkingWalkCreature || !isPlayerVisibleForScheduling()) {
			return;
		}

		stopEventWalk();
		addEventWalk();
	});
}

void Creature::onCreatureAppear(const std::shared_ptr<Creature> &creature, bool isLogin) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (creature.get() == this) {
		if (isLogin) {
			setLastPosition(getPosition());
		}
	}
}

void Creature::onRemoveCreature(const std::shared_ptr<Creature> &creature, bool) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	onCreatureDisappear(creature, true);

	// Update player from monster target list (avoid memory usage after clean)
	if (const auto &monster = getMonster(); monster && monster->getAttackedCreature() == creature) {
		monster->setAttackedCreature(creature);
		monster->setFollowCreature(creature);
	}
}

void Creature::onCreatureDisappear(const std::shared_ptr<Creature> &creature, bool isLogout) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (getAttackedCreature() == creature) {
		setAttackedCreature(nullptr);
		onAttackedCreatureDisappear(isLogout);
	}

	if (getFollowCreature() == creature) {
		setFollowCreature(nullptr);
		onFollowCreatureDisappear(isLogout);
	}
}

void Creature::onChangeZone(ZoneType_t zone) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	const auto &attackedCreature = getAttackedCreature();
	if (attackedCreature && zone == ZONE_PROTECTION) {
		onCreatureDisappear(attackedCreature, false);
	}
}

void Creature::onAttackedCreatureChangeZone(ZoneType_t zone) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (zone == ZONE_PROTECTION) {
		const auto &attackedCreature = getAttackedCreature();
		if (attackedCreature) {
			onCreatureDisappear(attackedCreature, false);
		}
	}
}

void Creature::checkSummonMove(const Position &newPos, bool teleportSummon) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (hasSummons()) {
		std::vector<std::shared_ptr<Creature>> despawnMonsterList;
		for (const auto &summon : getSummons()) {
			if (!summon) {
				continue;
			}

			const auto &pos = summon->getPosition();
			const auto &monster = summon->getMonster();
			const auto &tile = getTile();
			bool protectionZoneCheck = tile ? tile->hasFlag(TILESTATE_PROTECTIONZONE) : false;
			// Check if any of our summons is out of range (+/- 0 floors or 15 tiles away)
			bool checkSummonDist = Position::getDistanceZ(newPos, pos) > 0 || (std::max<int32_t>(Position::getDistanceX(newPos, pos), Position::getDistanceY(newPos, pos)) > 15);
			// Check if any of our summons is out of range (+/- 2 floors or 30 tiles away)
			bool checkRemoveDist = Position::getDistanceZ(newPos, pos) > 2 || (std::max<int32_t>(Position::getDistanceX(newPos, pos), Position::getDistanceY(newPos, pos)) > 30);

			if ((monster && monster->isFamiliar() && checkSummonDist) || (teleportSummon && !protectionZoneCheck && checkSummonDist)) {
				const auto &creatureMaster = summon->getMaster();
				if (!creatureMaster) {
					continue;
				}

				if (const auto &masterTile = creatureMaster->getTile()) {
					if (masterTile->hasFlag(TILESTATE_TELEPORT)) {
						g_logger().warn("[{}] cannot teleport summon, position has teleport. {}", __FUNCTION__, creatureMaster->getPosition().toString());
					} else {
						g_game().internalTeleport(summon, creatureMaster->getPosition(), true);
						continue;
					}
				}
			}

			if (monster && monster->isSummon() && !monster->isFamiliar() && !teleportSummon && checkRemoveDist) {
				despawnMonsterList.push_back(summon);
			}
		}

		for (const auto &despawnCreature : despawnMonsterList) {
			if (!despawnMonsterList.empty()) {
				g_game().removeCreature(despawnCreature, true);
			}
		}
	}
}

void Creature::onCreatureMove(const std::shared_ptr<Creature> &creature, const std::shared_ptr<Tile> &newTile, const Position &newPos, const std::shared_ptr<Tile> &oldTile, const Position &oldPos, bool teleport) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (hasTrackedConditionType(CONDITION_ROOTED) && hasCondition(CONDITION_ROOTED)) {
		resetMovementState();
		return;
	}

	const bool selfMove = creature.get() == this;
	if (!selfMove) {
		// Compare control-block identity without promoting weak references for every spectator movement.
		const auto isTrackedCreature = [&creature](const std::weak_ptr<Creature> &trackedCreature) {
			return !trackedCreature.owner_before(creature) && !creature.owner_before(trackedCreature);
		};
		if (!isTrackedCreature(m_followCreature) && !isTrackedCreature(m_attackedCreature)) {
			return;
		}
	}

	if (selfMove) {
		lastStep = OTSYS_TIME();
		lastStepCost = 1;

		if (!teleport) {
			if (oldPos.z != newPos.z) {
				lastStepCost = WALK_FLOOR_CHANGE_EXTRA_COST;
			} else if (Position::getDistanceX(newPos, oldPos) >= 1 && Position::getDistanceY(newPos, oldPos) >= 1) {
				lastStepCost = WALK_DIAGONAL_EXTRA_COST;
			}
		} else {
			stopEventWalk();
		}

		bool configTeleportSummons = g_configManager().getBoolean(TELEPORT_SUMMONS);
		checkSummonMove(newPos, configTeleportSummons);
		if (isLostSummon()) {
			handleLostSummon(configTeleportSummons);
		}

		if (const auto &player = creature->getPlayer()) {
			if (player->isExerciseTraining()) {
				player->setTraining(false);
			}
		}

		if (newTile->getZoneType() != oldTile->getZoneType()) {
			onChangeZone(getZoneType());
		}
	}

	const auto &followCreature = getFollowCreature();
	if (followCreature && (creature.get() == this || creature == followCreature)) {
		if (hasFollowPath) {
			isUpdatingPath = true;
			updateCreatureWalk();
		}

		if (newPos.z != oldPos.z || !canSee(followCreature->getPosition())) {
			onCreatureDisappear(followCreature, false);
		}
	}

	const auto &attackedCreature = getAttackedCreature();
	if (attackedCreature && (creature == attackedCreature || creature.get() == this)) {
		if (newPos.z != oldPos.z || !canSee(attackedCreature->getPosition())) {
			onCreatureDisappear(attackedCreature, false);
		} else {
			if (hasExtraSwing()) {
				// our target is moving lets see if we can get in hit
				checkCreatureAttack();
			}

			if (newTile->getZoneType() != oldTile->getZoneType()) {
				onAttackedCreatureChangeZone(attackedCreature->getZoneType());
			}
		}
	}
}

void Creature::onDeath() {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	bool lastHitUnjustified = false;
	bool mostDamageUnjustified = false;
	const auto &lastHitCreature = g_game().getCreatureByID(lastHitCreatureId);
	const auto &thisPlayer = getPlayer();
	const auto &thisCreature = getCreature();
	const auto &thisMaster = getMaster();
	const auto &thisMonster = getMonster();
	const bool expertDeath = thisPlayer && ExpertPvp::isEnabled() && getZoneType() != ZONE_PVP;
	std::unordered_set<std::shared_ptr<Player>> participants;
	std::shared_ptr<Creature> lastHitCreatureMaster;
	if (lastHitCreature && thisPlayer) {
		/**
		 * @deprecated -- This is here to trigger the deprecated onKill events in lua
		 */
		lastHitCreature->deprecatedOnKilledCreature(thisCreature, true);
		if (!expertDeath) {
			lastHitUnjustified = lastHitCreature->onKilledPlayer(thisPlayer, true);
		}
		lastHitCreatureMaster = lastHitCreature->getMaster();
		if (getZoneType() == ZONE_PVP) {
			setDropLoot(false);
			setSkillLoss(false);
		}
	} else {
		lastHitCreatureMaster = nullptr;
	}

	std::shared_ptr<Creature> mostDamageCreature = nullptr;

	const int64_t timeNow = OTSYS_TIME();
	const uint32_t inFightTicks = g_configManager().getNumber(PZ_LOCKED);
	int32_t mostDamage = 0;
	std::map<std::shared_ptr<Creature>, uint64_t> experienceMap;
	std::unordered_set<std::shared_ptr<Player>> killers;

	for (const auto &[creatureId, damageInfo] : damageMap) {
		if (creatureId == 0) {
			continue;
		}

		if (auto attacker = g_game().getCreatureByID(creatureId)) {
			const auto &[total, ticks] = damageInfo;
			if (total == 0 || ticks == 0) {
				continue;
			}

			if (total > mostDamage && timeNow - ticks <= inFightTicks) {
				mostDamage = total;
				mostDamageCreature = attacker;
			}

			if (attacker != thisCreature) {
				const uint64_t gainExp = getGainedExperience(attacker);
				const auto &attackerMaster = attacker->getMaster() ? attacker->getMaster() : attacker;
				if (const auto &attackerPlayer = attackerMaster->getPlayer()) {
					const auto &party = attackerPlayer->getParty();
					killers.insert(attackerPlayer);
					if (expertDeath && timeNow - ticks <= inFightTicks) {
						participants.insert(attackerPlayer);
					}
					if (party && party->getLeader() && party->isSharedExperienceActive() && party->isSharedExperienceEnabled()) {
						attacker = party->getLeader();
						killers.insert(party->getLeader());
						if (!expertDeath) {
							mostDamageCreature = attacker;
						}

						for (const auto &partyMember : party->getMembers()) {
							killers.insert(partyMember);
						}
					}
				}

				auto tmpIt = experienceMap.find(attacker);
				if (tmpIt == experienceMap.end()) {
					experienceMap[attacker] = gainExp;
				} else {
					tmpIt->second += gainExp;
				}
			}
		}
	}

	for (const auto &[creature, experience] : experienceMap) {
		creature->onGainExperience(experience, thisCreature);
	}

	const auto &mostDamageCreatureMaster = mostDamageCreature ? mostDamageCreature->getMaster() : nullptr;
	mostDamageCreature = mostDamageCreatureMaster ? mostDamageCreatureMaster : mostDamageCreature;

	if (expertDeath) {
		const auto finalActor = lastHitCreatureMaster ? lastHitCreatureMaster : lastHitCreature;
		const auto finalPlayer = finalActor ? finalActor->getPlayer() : nullptr;
		if (finalPlayer) {
			participants.insert(finalPlayer);
		}
		participants.erase(thisPlayer);
		thisPlayer->collectExpertAggressors(participants);
		const double weight = ExpertPvp::fragWeight(participants.size());
		for (const auto &participant : participants) {
			const bool unjustified = participant->onKilledPlayerFrag(thisPlayer, participant == finalPlayer, true, weight);
			if (participant == finalPlayer) {
				lastHitUnjustified = unjustified;
			}
			if (participant == mostDamageCreature) {
				mostDamageUnjustified = unjustified;
			}
			killers.insert(participant);
		}
	}

	for (const auto &killer : killers) {
		if (thisMonster) {
			killer->onKilledMonster(thisMonster);
		} else if (thisPlayer) {
			bool isResponsible = mostDamageCreature == killer || (mostDamageCreatureMaster && mostDamageCreatureMaster == killer);
			if (!expertDeath && isResponsible && !lastHitUnjustified) {
				killer->onKilledPlayer(thisPlayer, false);
			}

			killer->removeAttacked(thisPlayer);
		}
	}

	/**
	 * @deprecated -- This is here to trigger the deprecated onKill events in lua
	 */
	if (mostDamageCreature && (mostDamageCreature != lastHitCreature || thisMonster) && mostDamageCreature != lastHitCreatureMaster) {
		if (lastHitCreature != mostDamageCreatureMaster && (lastHitCreatureMaster == nullptr || mostDamageCreatureMaster != lastHitCreatureMaster)) {
			const bool legacyUnjustified = mostDamageCreature->deprecatedOnKilledCreature(thisCreature, false);
			if (!expertDeath) {
				mostDamageUnjustified = legacyUnjustified;
			}
		}
	}

	const auto &mostDamagePlayer = mostDamageCreature ? mostDamageCreature->getPlayer() : nullptr;
	const auto &mostMasterPlayer = mostDamageCreatureMaster ? mostDamageCreatureMaster->getPlayer() : nullptr;
	bool killedByPlayer = mostDamagePlayer || mostMasterPlayer;
	if (thisPlayer) {
		g_metrics().addCounter(
			"player_death",
			1,
			{
				{ "name", getNameDescription() },
				{ "level", std::to_string(thisPlayer->getLevel()) },
				{ "most_damage_creature", mostDamageCreature ? mostDamageCreature->getName() : "(none)" },
				{ "last_hit_creature", lastHitCreature ? lastHitCreature->getName() : "(none)" },
				{ "most_damage_dealt", std::to_string(mostDamage) },
				{ "most_damage_creature_master", mostDamageCreatureMaster ? mostDamageCreatureMaster->getName() : "(none)" },
				{ "most_damage_unjustified", std::to_string(mostDamageUnjustified) },
				{ "last_hit_unjustified", std::to_string(lastHitUnjustified) },
				{ "by_player", std::to_string(killedByPlayer) },
			}
		);
	} else {
		std::string killerName = mostDamageCreature ? mostDamageCreature->getName() : "(none)";
		if (mostDamageCreatureMaster) {
			killerName = mostDamageCreatureMaster->getName();
		}
		g_metrics().addCounter(
			"monster_death",
			1,
			{
				{ "name", getName() },
				{ "killer", killerName },
				{ "is_summon", std::to_string(thisMaster ? true : false) },
				{ "by_player", std::to_string(killedByPlayer) },
			}
		);
	}

	bool droppedCorpse = dropCorpse(lastHitCreature, mostDamageCreature, lastHitUnjustified, mostDamageUnjustified);
	death(lastHitCreature);

	if (droppedCorpse && !thisPlayer) {
		g_game().removeCreature(thisCreature, false);
	}

	if (thisMaster) {
		removeMaster();
	}
}

bool Creature::dropCorpse(const std::shared_ptr<Creature> &lastHitCreature, const std::shared_ptr<Creature> &mostDamageCreature, bool lastHitUnjustified, bool mostDamageUnjustified) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (!lootDrop && getMonster()) {
		if (getMaster()) {
			// Scripting event onDeath
			const CreatureEventList &deathEvents = getCreatureEvents(CREATURE_EVENT_DEATH);
			for (const auto &deathEventPtr : deathEvents) {
				deathEventPtr->executeOnDeath(static_self_cast<Creature>(), nullptr, lastHitCreature, mostDamageCreature, lastHitUnjustified, mostDamageUnjustified);
			}
		}

		g_game().addMagicEffect(getPosition(), CONST_ME_POFF);
	} else {
		std::shared_ptr<Item> splash;
		switch (getRace()) {
			case RACE_VENOM:
				splash = Item::CreateItem(ITEM_FULLSPLASH, FLUID_SLIME);
				break;

			case RACE_BLOOD:
				splash = Item::CreateItem(ITEM_FULLSPLASH, FLUID_BLOOD);
				break;

			case RACE_INK:
				splash = Item::CreateItem(ITEM_FULLSPLASH, FLUID_INK);
				break;

			case RACE_CHOCOLATE:
				splash = Item::CreateItem(ITEM_FULLSPLASH, FLUID_CHOCOLATE);
				break;

			case RACE_CANDY:
				splash = Item::CreateItem(ITEM_FULLSPLASH, FLUID_CANDY);
				break;

			default:
				splash = nullptr;
				break;
		}

		const auto &tile = getTile();
		if (tile && splash) {
			g_game().internalAddItem(tile, splash, INDEX_WHEREEVER, FLAG_NOLIMIT);
			splash->startDecaying();
		}

		const auto &corpse = getCorpse(lastHitCreature, mostDamageCreature);
		if (tile && corpse) {
			g_game().internalAddItem(tile, corpse, INDEX_WHEREEVER, FLAG_NOLIMIT);
			dropLoot(corpse->getContainer(), lastHitCreature);
			corpse->startDecaying();
			const bool disallowedCorpses = corpse->isRewardCorpse() || (corpse->getID() == ITEM_MALE_CORPSE || corpse->getID() == ITEM_FEMALE_CORPSE);
			const auto &player = mostDamageCreature ? mostDamageCreature->getPlayer() : nullptr;
			const auto &corpseContainer = corpse->getContainer();
			if (corpseContainer && player && !disallowedCorpses) {
				const auto &monster = getMonster();
				if (monster && !monster->isRewardBoss()) {
					auto collorMessage = player->getProtocolVersion() > 1200;
					auto suffix = corpseContainer->getAttribute<std::string>(ItemAttribute_t::LOOTMESSAGE_SUFFIX);
					std::string lootMessage = fmt::format("Loot of {}: {}", getNameDescription(), corpseContainer->getContentDescription(collorMessage));
					if (!suffix.empty()) {
						lootMessage = fmt::format("{} ({})", lootMessage, suffix);
					}
					player->sendLootMessage(fmt::format("{}.", lootMessage));
				}

				FindPathParams fpp;
				fpp.minTargetDist = 0;
				fpp.maxTargetDist = 1;
				fpp.fullPathSearch = true;
				fpp.clearSight = true;
				fpp.maxSearchDist = 0;

				std::vector<Direction> dirList;
				auto isReachable = g_game().map.getPathMatching(player->getPosition(), dirList, FrozenPathingConditionCall(corpse->getPosition()), fpp);

				if (player->checkAutoLoot(monster->isRewardBoss()) && isReachable) {
					g_dispatcher().addEvent([player, corpseContainer, corpsePosition = corpse->getPosition()] {
						g_game().playerQuickLootCorpse(player, corpseContainer, corpsePosition);
					},
					                        "Game::playerQuickLootCorpse");
				}

				corpse->sendUpdateToClient(player);
			}
		}

		// Scripting event onDeath
		for (const auto &deathEventPtr : getCreatureEvents(CREATURE_EVENT_DEATH)) {
			if (deathEventPtr) {
				deathEventPtr->executeOnDeath(static_self_cast<Creature>(), corpse, lastHitCreature, mostDamageCreature, lastHitUnjustified, mostDamageUnjustified);
			}
		}
	}

	return true;
}

bool Creature::hasBeenAttacked(uint32_t attackerId) {
	auto it = damageMap.find(attackerId);
	if (it == damageMap.end()) {
		return false;
	}
	return (OTSYS_TIME() - it->second.ticks) <= g_configManager().getNumber(PZ_LOCKED);
}

std::shared_ptr<Item> Creature::getCorpse(const std::shared_ptr<Creature> &, const std::shared_ptr<Creature> &) {
	if (getLookCorpse() != 0) {
		return Item::CreateItem(getLookCorpse());
	}
	return nullptr;
}

void Creature::changeHealth(int32_t healthChange, bool sendHealthChange /* = true*/) {
	if (isLifeless()) {
		return;
	}

	int32_t oldHealth = health;

	if (healthChange > 0) {
		health += std::min<int32_t>(healthChange, getMaxHealth() - health);
	} else {
		health = std::max<int32_t>(0, health + healthChange);
	}

	if (sendHealthChange && oldHealth != health) {
		g_game().addCreatureHealth(static_self_cast<Creature>());
	}
	if (health <= 0) {
		std::function<void()> deathEvent = [self = std::weak_ptr<Creature>(getCreature())] {
			if (const auto &creature = self.lock()) {
				if (!creature->isRemoved()) {
					g_game().afterCreatureZoneChange(creature, creature->getZones(), {});
					creature->onDeath();
				}
			}
		};
		if (!g_dispatcher().addEvent(std::move(deathEvent), "Game::executeDeath")
		    && g_dispatcher().context().getType() != DispatcherType::None
		    && !g_dispatcher().context().isBarrierParallel()) {
			deathEvent();
		}
	}
}

void Creature::changeMana(int32_t manaChange) {
	if (manaChange > 0) {
		mana += std::min<int32_t>(manaChange, getMaxMana() - mana);
	} else {
		mana = std::max<int32_t>(0, mana + manaChange);
	}
}

void Creature::gainHealth(const std::shared_ptr<Creature> &healer, int32_t healthGain) {
	changeHealth(healthGain);
	if (healer) {
		healer->onTargetCreatureGainHealth(static_self_cast<Creature>(), healthGain);
	}
}

void Creature::drainHealth(const std::shared_ptr<Creature> &attacker, int32_t damage) {
	changeHealth(-damage, false);

	if (attacker) {
		attacker->onAttackedCreatureDrainHealth(static_self_cast<Creature>(), damage);
	}
}

void Creature::drainMana(const std::shared_ptr<Creature> &attacker, int32_t manaLoss, int32_t creditedDamage) {
	onAttacked();
	changeMana(-manaLoss);

	if (attacker) {
		addDamagePoints(attacker, creditedDamage >= 0 ? creditedDamage : manaLoss);
	}
}

// Wheel of destiny - mitigation system for creature
void Creature::mitigateDamage(const CombatType_t &combatType, BlockType_t &blockType, int32_t &damage) const {
	if (combatType != COMBAT_MANADRAIN && combatType != COMBAT_LIFEDRAIN && combatType != COMBAT_AGONYDAMAGE) { // Increase mitigate damage
		auto originalDamage = damage;
		damage -= (damage * getMitigation()) / 100.;
		g_logger().trace("[mitigation] creature: {}, original damage: {}, mitigation damage: {}", getName(), originalDamage, damage);

		if (damage <= 0) {
			damage = 0;
			blockType = BLOCK_ARMOR;
		}
	}
}

void Creature::applyAbsorbDamageModifications(const std::shared_ptr<Creature> &attacker, int32_t &damage, CombatType_t combatType, bool applyElementalPierce /* = true */) const {
	if (combatType != COMBAT_HEALING && damage != 0) {
		// Pierce can leave a fraction of a percent, so the resistance is not cut to a whole number.
		auto resistance = static_cast<double>(getAbsorbPercent(combatType));
		const auto &attackerPlayer = applyElementalPierce && attacker ? attacker->getPlayer() : nullptr;
		if (resistance > 0 && attackerPlayer) {
			const double pierce = std::clamp(attackerPlayer->weaponProficiency().getElementalPierce(combatType), 0.0, 1.0);
			resistance *= 1.0 - pierce;
		}
		if (resistance != 0) {
			damage -= std::round(damage * resistance / 100.);
		}
		int32_t value = getAbsorbFlat(combatType);
		if (value != 0) {
			damage = std::max(0, damage + value);
		}

		if (attacker) {
			value = attacker->getIncreasePercent(combatType);
			if (value != 0) {
				damage += std::round(damage * value / 100.f);
			}
		}
	}
}

BlockType_t Creature::blockHit(const std::shared_ptr<Creature> &attacker, const CombatType_t &combatType, int32_t &damage, bool checkDefense /* = false */, bool checkArmor /* = false */, bool /* field  = false */, bool applyElementalPierce /* = true */) {
	BlockType_t blockType = BLOCK_NONE;

	// Apply skills 12.72 absorbs damage
	applyAbsorbDamageModifications(attacker, damage, combatType, applyElementalPierce);

	if (getMonster() && g_configManager().getBoolean(DISABLE_MONSTER_ARMOR)) {
		checkDefense = false;
		checkArmor = false;
	}

	if (isImmune(combatType)) {
		damage = 0;
		blockType = BLOCK_IMMUNITY;
	} else if (checkDefense || checkArmor) {
		bool hasDefense = false;

		if (blockCount > 0) {
			--blockCount;
			hasDefense = true;
		}

		if (checkDefense && hasDefense && canUseDefense) {
			int32_t defense = getDefense();
			damage -= uniform_random(defense / 2, defense);
			if (damage <= 0) {
				damage = 0;
				blockType = BLOCK_DEFENSE;
				checkArmor = false;
			}
		}

		if (checkArmor) {
			int32_t armor = getArmor();
			if (combatType == COMBAT_PHYSICALDAMAGE && attacker) {
				if (const auto &attackerPlayer = attacker->getPlayer()) {
					const double armorPenetration = std::clamp(attackerPlayer->weaponProficiency().getStat(WeaponProficiencyBonus_t::ARMOR_PENETRATION), 0.0, 1.0);
					armor = static_cast<int32_t>(std::round(static_cast<double>(armor) * (1.0 - armorPenetration)));
				}
			}
			if (armor > 3) {
				damage -= uniform_random(armor / 2, armor - (armor % 2 + 1));
			} else if (armor > 0) {
				--damage;
			}

			if (damage <= 0) {
				damage = 0;
				blockType = BLOCK_ARMOR;
			}
		}

		if (hasDefense && blockType != BLOCK_NONE) {
			onBlockHit();
		}
	}

	if (attacker) {
		attacker->onAttackedCreature(static_self_cast<Creature>());
		attacker->onAttackedCreatureBlockHit(blockType);
	}

	if (damage != 0) {
		mitigateDamage(combatType, blockType, damage);
	}

	if (damage != 0) {
		onTakeDamage(attacker, damage);
	}
	onAttacked();
	return blockType;
}

bool Creature::setAttackedCreature(const std::shared_ptr<Creature> &creature) {
	if (creature) {
		const auto &monster = getMonster();
		const auto &tile = getTile();
		if (monster && monster->isFamiliar() && tile && tile->hasFlag(TILESTATE_PROTECTIONZONE)) {
			return false;
		}

		const Position &creaturePos = creature->getPosition();
		if (creaturePos.z != getPosition().z || !canSee(creaturePos)) {
			m_attackedCreature.reset();
			return false;
		}

		m_attackedCreature = creature;
		onAttackedCreature(creature);
		creature->onAttacked();
	} else {
		m_attackedCreature.reset();
	}

	for (const auto &summon : m_summons) {
		summon->setAttackedCreature(creature);
	}
	return true;
}

void Creature::getPathSearchParams(const std::shared_ptr<Creature> &, FindPathParams &fpp) {
	fpp.fullPathSearch = !hasFollowPath;
	fpp.clearSight = true;
	fpp.maxSearchDist = 12;
	fpp.minTargetDist = 1;
	fpp.maxTargetDist = 1;
}

void Creature::goToFollowCreature_async(std::function<void()> &&onComplete) {
	if (isDead()) {
		return;
	}

	if (!hasAsyncTaskFlag(Pathfinder) && onComplete) {
		g_dispatcher().addEvent(std::move(onComplete), "Creature::goToFollowCreature_async");
	}

	setAsyncTaskFlag(Pathfinder, true);
}

void Creature::goToFollowCreature() {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	const auto &followCreature = getFollowCreature();
	if (!followCreature) {
		return;
	}

	const auto &monster = getMonster();

	if (isSummon() && !monster->isFamiliar() && !canFollowMaster()) {
		monster->supersedeFollowPathCompute();
		listWalkDir.clear();
		return;
	}

	const Position followPosition = followCreature->getPosition();
	const Position currentPosition = getPosition();
	bool executeOnFollow = true;
	std::vector<Direction> listDir;
	listDir.reserve(128);

	FindPathParams fpp;
	getPathSearchParams(followCreature, fpp);

	if (monster && !monster->getMaster() && (monster->isFleeing() || fpp.maxTargetDist > 1)) {
		Direction dir = DIRECTION_NONE;

		if (monster->isFleeing()) {
			monster->getDistanceStep(followPosition, dir, true);
		} else if (!monster->getDistanceStep(followPosition, dir)) { // maxTargetDist > 1
			// if we can't get anything then let the A* calculate
			executeOnFollow = false;
		} else if (dir != DIRECTION_NONE) {
			listDir.push_back(dir);
			hasFollowPath = true;
		}
	}

	if (listDir.empty()) {
		bool currentPositionSatisfiesFollow = false;
		if (fpp.minTargetDist == fpp.maxTargetDist) {
			// Flexible ranges may still need A* to find a better distance.
			int32_t bestMatch = 0;
			currentPositionSatisfiesFollow = FrozenPathingConditionCall(followPosition)(currentPosition, currentPosition, fpp, bestMatch);
		}

		if (currentPositionSatisfiesFollow) {
			hasFollowPath = true;
		} else if (monster && monster->requestFollowPathCompute(followCreature, fpp, executeOnFollow)) {
			return;
		} else {
			hasFollowPath = getPathTo(followPosition, listDir, fpp);
		}
	}

	if (monster) {
		monster->supersedeFollowPathCompute();
	}
	startAutoWalk(listDir);

	if (executeOnFollow) {
		onFollowCreatureComplete(followCreature);
	}
}

bool Creature::canFollowMaster() const {
	const auto &master = getMaster();
	if (!master) {
		return false;
	}
	const auto &tile = master->getTile();
	return tile && !tile->hasFlag(TILESTATE_PROTECTIONZONE) && (canSeeInvisibility() || !master->isInvisible());
}

bool Creature::setFollowCreature(const std::shared_ptr<Creature> &creature) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (creature) {
		if (getFollowCreature() == creature) {
			return true;
		}

		if (hasCondition(CONDITION_FEARED)) {
			m_followCreature.reset();
			return false;
		}

		const Position &creaturePos = creature->getPosition();
		if (creaturePos.z != getPosition().z || !canSee(creaturePos)) {
			m_followCreature.reset();
			return false;
		}

		if (!listWalkDir.empty()) {
			listWalkDir.clear();
			onWalkAborted();
		}

		hasFollowPath = true;
		forceUpdateFollowPath = false;
		m_followCreature = creature;
		isUpdatingPath = true;
	} else {
		isUpdatingPath = false;
		m_followCreature.reset();
	}

	onFollowCreature(creature);
	return true;
}

double Creature::getDamageRatio(const std::shared_ptr<Creature> &attacker) const {
	uint32_t totalDamage = 0;
	uint32_t attackerDamage = 0;

	for (const auto &[attackerId, damageInfo] : damageMap) {
		const auto &[totalDamageValue, ticks] = damageInfo;
		if (attackerId == 0 || totalDamageValue == 0) {
			continue;
		}

		totalDamage += totalDamageValue;
		if (attackerId == attacker->getID()) {
			attackerDamage += totalDamageValue;
		}
	}

	if (totalDamage == 0) {
		return 0;
	}

	return (static_cast<double>(attackerDamage) / totalDamage);
}

uint64_t Creature::getGainedExperience(const std::shared_ptr<Creature> &attacker) const {
	return std::floor(getDamageRatio(attacker) * getLostExperience());
}

void Creature::addDamagePoints(const std::shared_ptr<Creature> &attacker, int32_t damagePoints) {
	if (damagePoints <= 0) {
		return;
	}

	uint32_t attackerId = attacker->id;

	auto it = damageMap.find(attackerId);
	if (it == damageMap.end()) {
		CountBlock_t cb {};
		cb.ticks = OTSYS_TIME();
		cb.total = damagePoints;
		damageMap[attackerId] = cb;
	} else {
		it->second.total += damagePoints;
		it->second.ticks = OTSYS_TIME();
	}

	lastHitCreatureId = attackerId;
}

void Creature::onAddCondition(ConditionType_t type) {
	if (type == CONDITION_PARALYZE && hasCondition(CONDITION_HASTE)) {
		removeCondition(CONDITION_HASTE);
	} else if (type == CONDITION_HASTE && hasCondition(CONDITION_PARALYZE)) {
		removeCondition(CONDITION_PARALYZE);
	}
}

void Creature::onAddCombatCondition(ConditionType_t) {
	//
}

void Creature::onEndCondition(ConditionType_t) {
	//
}

void Creature::onTickCondition(ConditionType_t type, bool &bRemove) {
	const auto &tile = getTile();
	const auto &field = tile ? tile->getFieldItem() : nullptr;
	if (!field) {
		return;
	}

	switch (type) {
		case CONDITION_FIRE:
			bRemove = (field->getCombatType() != COMBAT_FIREDAMAGE);
			break;
		case CONDITION_ENERGY:
			bRemove = (field->getCombatType() != COMBAT_ENERGYDAMAGE);
			break;
		case CONDITION_POISON:
			bRemove = (field->getCombatType() != COMBAT_EARTHDAMAGE);
			break;
		case CONDITION_FREEZING:
			bRemove = (field->getCombatType() != COMBAT_ICEDAMAGE);
			break;
		case CONDITION_DAZZLED:
			bRemove = (field->getCombatType() != COMBAT_HOLYDAMAGE);
			break;
		case CONDITION_CURSED:
			bRemove = (field->getCombatType() != COMBAT_DEATHDAMAGE);
			break;
		case CONDITION_DROWN:
			bRemove = (field->getCombatType() != COMBAT_DROWNDAMAGE);
			break;
		case CONDITION_BLEEDING:
			bRemove = (field->getCombatType() != COMBAT_PHYSICALDAMAGE);
			break;
		default:
			break;
	}
}

void Creature::onCombatRemoveCondition(const std::shared_ptr<Condition> &condition) {
	removeCondition(condition);
}

void Creature::onAttacked() {
	//
}

void Creature::onAttackedCreatureDrainHealth(const std::shared_ptr<Creature> &target, int32_t points) {
	if (!target || points <= 0) {
		return;
	}

	target->addDamagePoints(static_self_cast<Creature>(), points);
}

void Creature::onAttackedCreatureKilled(const std::shared_ptr<Creature> &target) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (target != getCreature()) {
		uint64_t gainExp = target->getGainedExperience(static_self_cast<Creature>());
		onGainExperience(gainExp, target);
	}
}

bool Creature::deprecatedOnKilledCreature(const std::shared_ptr<Creature> &target, bool lastHit) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	const auto &master = getMaster();
	if (master) {
		master->deprecatedOnKilledCreature(target, lastHit);
	}

	// scripting event - onKill
	const CreatureEventList &killEvents = getCreatureEvents(CREATURE_EVENT_KILL);
	for (const auto &killEventPtr : killEvents) {
		killEventPtr->executeOnKill(static_self_cast<Creature>(), target, lastHit);
	}
	return false;
}

void Creature::onGainExperience(uint64_t gainExp, const std::shared_ptr<Creature> &target) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	const auto &master = getMaster();
	if (gainExp == 0 || !master) {
		return;
	}

	const auto &m = getMonster();
	if (!m->isFamiliar()) {
		gainExp /= 2;
	}

	master->onGainExperience(gainExp, target);

	if (!m->isFamiliar()) {
		auto spectators = Spectators().find<Player>(position);
		if (spectators.empty()) {
			return;
		}

		TextMessage message(MESSAGE_EXPERIENCE_OTHERS, fmt::format("{} gained {} experience point{}.", ucfirst(getNameDescription()), gainExp, (gainExp != 1 ? "s" : "")));
		message.position = position;
		message.primary.color = TEXTCOLOR_WHITE_EXP;
		message.primary.value = gainExp;

		for (const auto &spectator : spectators) {
			spectator->getPlayer()->sendTextMessage(message);
		}
	}
}

bool Creature::setMaster(const std::shared_ptr<Creature> &newMaster, bool reloadCreature /* = false*/) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	// Persists if this creature has ever been a summon
	this->summoned = true;
	const auto &oldMaster = getMaster();

	if (!newMaster && !oldMaster) {
		return false;
	}
	const auto &self = getCreature();

	// Reloading summon icon/knownCreature and reset informations (follow/dropLoot/skillLoss)
	if (reloadCreature) {
		setFollowCreature(nullptr);
		setDropLoot(false);
		setSkillLoss(false);
		g_game().reloadCreature(self);
	}
	if (newMaster) {
		newMaster->m_summons.emplace_back(self);
	}

	m_master = newMaster;

	if (oldMaster) {
		auto it = std::ranges::find(oldMaster->m_summons, self);
		if (it != oldMaster->m_summons.end()) {
			oldMaster->m_summons.erase(it);
		}
	}
	return true;
}

bool Creature::addCondition(const std::shared_ptr<Condition> &condition, bool attackerPlayer /* = false*/) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (condition == nullptr) {
		return false;
	}
	const ConditionType_t type = condition->getType();
	if (isSuppress(type, attackerPlayer)) {
		return false;
	}
	const auto &prevCond = getCondition(type, condition->getId(), condition->getSubId());
	if (prevCond) {
		prevCond->addCondition(getCreature(), condition);
		return true;
	}

	if (condition->startCondition(getCreature())) {
		conditions.emplace_back(condition);
		trackAddedCondition(type);
		onAddCondition(type);
		return true;
	}

	return false;
}

bool Creature::addCombatCondition(const std::shared_ptr<Condition> &condition, bool attackerPlayer /* = false*/) {
	if (condition == nullptr) {
		return false;
	}

	ConditionType_t type = condition->getType();

	if (!addCondition(condition, attackerPlayer)) {
		return false;
	}

	onAddCombatCondition(type);
	return true;
}

void Creature::removeCondition(ConditionType_t type) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (!hasTrackedConditionType(type)) {
		return;
	}

	auto it = conditions.begin(), end = conditions.end();
	while (it != end) {
		std::shared_ptr<Condition> condition = *it;
		if (condition->getType() != type) {
			++it;
			continue;
		}

		it = conditions.erase(it);
		trackRemovedCondition(type);

		condition->endCondition(getCreature());

		onEndCondition(type);
	}
}

void Creature::removeCondition(ConditionType_t conditionType, ConditionId_t conditionId, bool force /* = false*/) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (!hasTrackedConditionType(conditionType)) {
		return;
	}

	auto it = conditions.begin();
	const auto end = conditions.end();
	while (it != end) {
		auto condition = *it;
		if (condition->getType() != conditionType || condition->getId() != conditionId) {
			++it;
			continue;
		}

		if (!force && conditionType == CONDITION_PARALYZE) {
			int32_t walkDelay = getWalkDelay();
			if (walkDelay > 0) {
				g_dispatcher().scheduleEvent(
					walkDelay, [creatureId = getID(), conditionType, conditionId] { g_game().forceRemoveCondition(creatureId, conditionType, conditionId); }, "Game::forceRemoveCondition"
				);
				return;
			}
		}

		it = conditions.erase(it);
		trackRemovedCondition(conditionType);

		condition->endCondition(getCreature());

		onEndCondition(conditionType);
	}
}

void Creature::removeCombatCondition(ConditionType_t type) {
	if (!hasTrackedConditionType(type)) {
		return;
	}

	std::vector<std::shared_ptr<Condition>> removeConditions;
	for (const auto &condition : conditions) {
		if (condition->getType() == type) {
			removeConditions.emplace_back(condition);
		}
	}

	for (const auto &condition : removeConditions) {
		onCombatRemoveCondition(condition);
	}
}

void Creature::removeCondition(const std::shared_ptr<Condition> &condition) {
	const auto it = std::ranges::find(conditions, condition);
	if (it == conditions.end()) {
		return;
	}

	const ConditionType_t type = condition->getType();
	conditions.erase(it);
	trackRemovedCondition(type);

	condition->endCondition(getCreature());
	onEndCondition(type);
}

std::shared_ptr<Condition> Creature::getCondition(ConditionType_t type) const {
	if (!hasTrackedConditionType(type)) {
		return nullptr;
	}

	for (const auto &condition : conditions) {
		if (condition->getType() == type) {
			return condition;
		}
	}
	return nullptr;
}

std::shared_ptr<Condition> Creature::getCondition(ConditionType_t type, ConditionId_t conditionId, uint32_t subId /* = 0*/) const {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (!hasTrackedConditionType(type)) {
		return nullptr;
	}

	for (const auto &condition : conditions) {
		if (condition->getType() == type && condition->getId() == conditionId && condition->getSubId() == subId) {
			return condition;
		}
	}
	return nullptr;
}

std::vector<std::shared_ptr<Condition>> Creature::getCleansableConditions() const {
	std::vector<std::shared_ptr<Condition>> cleansableConditions;
	bool hasHex = false;
	for (const auto &condition : conditions) {
		switch (condition->getType()) {
			case CONDITION_POISON:
			case CONDITION_FIRE:
			case CONDITION_ENERGY:
			case CONDITION_FREEZING:
			case CONDITION_CURSED:
			case CONDITION_DAZZLED:
			case CONDITION_BLEEDING:
			case CONDITION_PARALYZE:
			case CONDITION_ROOTED:
			case CONDITION_FEARED:
				// A suppressed condition has no effect now, so there is nothing to cleanse.
				if (!isSuppress(condition->getType(), false)) {
					cleansableConditions.emplace_back(condition);
				}
				break;

			case CONDITION_LESSERHEX:
			case CONDITION_INTENSEHEX:
			case CONDITION_GREATERHEX:
				// The levels of the hex are cleansed together, so they have one chance in the draw.
				if (!hasHex && !isSuppress(condition->getType(), false)) {
					cleansableConditions.emplace_back(condition);
					hasHex = true;
				}
				break;

			default:
				break;
		}
	}
	return cleansableConditions;
}

std::vector<std::shared_ptr<Condition>> Creature::getConditionsByType(ConditionType_t type) const {
	std::vector<std::shared_ptr<Condition>> conditionsVec;
	if (!hasTrackedConditionType(type)) {
		return conditionsVec;
	}

	for (const auto &condition : conditions) {
		if (condition->getType() == type) {
			conditionsVec.emplace_back(condition);
		}
	}
	return conditionsVec;
}

void Creature::executeConditions(uint32_t interval) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	auto it = conditions.begin(), end = conditions.end();
	while (it != end) {
		std::shared_ptr<Condition> condition = *it;
		if (!condition->executeCondition(getCreature(), interval)) {
			ConditionType_t type = condition->getType();

			it = conditions.erase(it);
			trackRemovedCondition(type);

			condition->endCondition(getCreature());

			onEndCondition(type);
		} else {
			++it;
		}
	}
}

bool Creature::hasCondition(ConditionType_t type, uint32_t subId /* = 0*/) const {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (isSuppress(type, false)) {
		return false;
	}
	if (!hasTrackedConditionType(type)) {
		return false;
	}

	int64_t timeNow = OTSYS_TIME();
	for (const auto &condition : conditions) {
		if (condition->getType() != type || condition->getSubId() != subId) {
			continue;
		}

		if (condition->getEndTime() >= timeNow || condition->getTicks() == -1) {
			return true;
		}
	}
	return false;
}

uint16_t Creature::getStepDuration(Direction dir) {
	if (isRemoved()) {
		return 0;
	}

	if (walk.needRecache()) {
		auto duration = std::floor(1000 * walk.groundSpeed / walk.calculatedStepSpeed);
		walk.duration = static_cast<uint16_t>(std::ceil(duration / SERVER_BEAT) * SERVER_BEAT);
	}

	auto duration = walk.duration;
	if ((dir & DIRECTION_DIAGONAL_MASK) != 0) {
		duration *= WALK_DIAGONAL_EXTRA_COST;
	} else if (const auto &monster = getMonster()) {
		if (monster->isTargetNearby() && !monster->isFleeing() && !monster->getMaster()) {
			duration *= WALK_TARGET_NEARBY_EXTRA_COST;
		}
	}

	return duration;
}

int64_t Creature::getEventStepTicks(WalkStartPolicy startPolicy) {
	const int64_t ret = getWalkDelay();
	if (ret > 0) {
		return ret;
	}

	const uint16_t stepDuration = getStepDuration();
	return startPolicy == WalkStartPolicy::ImmediateWhenReady && stepDuration > 0 ? 1 : stepDuration * lastStepCost;
}

LightInfo Creature::getCreatureLight() const {
	return internalLight;
}

uint16_t Creature::getSpeed() const {
	return std::clamp(baseSpeed + varSpeed, 0, static_cast<int>(std::numeric_limits<uint16_t>::max()));
}

void Creature::setSpeed(int32_t varSpeedDelta) {
	// Prevents creatures from not exceeding the maximum allowed speed
	if (getSpeed() >= PLAYER_MAX_SPEED) {
		return;
	}

	int32_t oldSpeed = getSpeed();
	varSpeed = varSpeedDelta;

	if (getSpeed() <= 0) {
		stopEventWalk();
		cancelNextWalk = true;
	} else if (oldSpeed <= 0 && !listWalkDir.empty()) {
		addEventWalk();
	}

	updateCalculatedStepSpeed();
}

void Creature::setCreatureLight(LightInfo lightInfo) {
	internalLight = lightInfo;
}

void Creature::setNormalCreatureLight() {
	internalLight = {};
}

bool Creature::registerCreatureEvent(const std::string &name) {
	const auto &event = g_creatureEvents().getEventByName(name);
	if (!event) {
		return false;
	}

	CreatureEventType_t type = event->getEventType();
	if (hasEventRegistered(type)) {
		for (const auto &creatureEventPtr : eventsList) {
			if (creatureEventPtr == event) {
				return false;
			}
		}
	} else {
		scriptEventsBitField |= static_cast<uint32_t>(1) << type;
	}

	eventsList.emplace_back(event);
	return true;
}

bool Creature::unregisterCreatureEvent(const std::string &name) {
	const auto &event = g_creatureEvents().getEventByName(name);
	if (!event) {
		return false;
	}

	CreatureEventType_t type = event->getEventType();
	if (!hasEventRegistered(type)) {
		return false;
	}

	bool resetTypeBit = true;

	auto it = eventsList.begin(), end = eventsList.end();
	while (it != end) {
		const auto curEvent = *it;
		if (curEvent == event) {
			it = eventsList.erase(it);
			continue;
		}

		if (curEvent->getEventType() == type) {
			resetTypeBit = false;
		}
		++it;
	}

	if (resetTypeBit) {
		scriptEventsBitField &= ~(static_cast<uint32_t>(1) << type);
	}
	return true;
}

std::shared_ptr<Cylinder> Creature::getParent() {
	return getTile();
}

void Creature::setParent(std::weak_ptr<Cylinder> cylinder) {
	const auto oldGroundSpeed = walk.groundSpeed;
	walk.groundSpeed = 150;

	if (const auto &lockedCylinder = cylinder.lock()) {
		const auto &newParent = lockedCylinder->getTile();
		position = newParent->getPosition();
		m_tile = newParent;

		if (newParent->getGround()) {
			const auto &it = Item::items[newParent->getGround()->getID()];
			if (it.speed > 0) {
				walk.groundSpeed = it.speed;
			}
		}
	}

	if (walk.groundSpeed != oldGroundSpeed) {
		walk.recache();
	}
}

// creature script events
bool Creature::hasEventRegistered(CreatureEventType_t event) const {
	return (0 != (scriptEventsBitField & (static_cast<uint32_t>(1) << event)));
}

CreatureEventList Creature::getCreatureEvents(CreatureEventType_t type) const {
	CreatureEventList tmpEventList;

	if (!hasEventRegistered(type)) {
		return tmpEventList;
	}

	for (const auto &creatureEventPtr : eventsList) {
		if (creatureEventPtr->getEventType() == type) {
			tmpEventList.emplace_back(creatureEventPtr);
		}
	}

	return tmpEventList;
}

bool FrozenPathingConditionCall::isInRange(const Position &startPos, const Position &testPos, const FindPathParams &fpp) const {
	if (fpp.fullPathSearch) {
		if (testPos.x > targetPos.x + fpp.maxTargetDist) {
			return false;
		}

		if (testPos.x < targetPos.x - fpp.maxTargetDist) {
			return false;
		}

		if (testPos.y > targetPos.y + fpp.maxTargetDist) {
			return false;
		}

		if (testPos.y < targetPos.y - fpp.maxTargetDist) {
			return false;
		}
	} else {
		int_fast32_t dx = Position::getOffsetX(startPos, targetPos);

		int32_t dxMax = (dx >= 0 ? fpp.maxTargetDist : 0);
		if (testPos.x > targetPos.x + dxMax) {
			return false;
		}

		int32_t dxMin = (dx <= 0 ? fpp.maxTargetDist : 0);
		if (testPos.x < targetPos.x - dxMin) {
			return false;
		}

		int_fast32_t dy = Position::getOffsetY(startPos, targetPos);

		int32_t dyMax = (dy >= 0 ? fpp.maxTargetDist : 0);
		if (testPos.y > targetPos.y + dyMax) {
			return false;
		}

		int32_t dyMin = (dy <= 0 ? fpp.maxTargetDist : 0);
		if (testPos.y < targetPos.y - dyMin) {
			return false;
		}
	}
	return true;
}
bool FrozenPathingConditionCall::operator()(const Position &startPos, const Position &testPos, const FindPathParams &fpp, int32_t &bestMatchDist) const {
	if (!isInRange(startPos, testPos, fpp)) {
		return false;
	}

	if (fpp.clearSight && !g_game().isSightClear(testPos, targetPos, true)) {
		return false;
	}

	int32_t testDist = std::max<int32_t>(Position::getDistanceX(targetPos, testPos), Position::getDistanceY(targetPos, testPos));
	if (fpp.maxTargetDist == 1) {
		if (testDist < fpp.minTargetDist || testDist > fpp.maxTargetDist) {
			return false;
		}
		return true;
	} else if (testDist <= fpp.maxTargetDist) {
		if (testDist < fpp.minTargetDist) {
			return false;
		}
		if (testDist == fpp.maxTargetDist) {
			bestMatchDist = 0;
			return true;
		} else if (testDist > bestMatchDist) { // not quite what we want, but the best so far
			bestMatchDist = testDist;
			return true;
		}
	}
	return false;
}

bool Creature::isInvisible() const {
	return std::ranges::find_if(conditions, [](const std::shared_ptr<Condition> &condition) {
			   return condition->getType() == CONDITION_INVISIBLE;
		   })
		!= conditions.end();
}

ZoneType_t Creature::getZoneType() {
	if (getTile()) {
		return getTile()->getZoneType();
	}

	return ZONE_NORMAL;
}

bool Creature::getPathTo(const Position &targetPos, std::vector<Direction> &dirList, const FindPathParams &fpp) {
	metrics::method_latency measure(__METRICS_METHOD_NAME__);
	if (fpp.maxSearchDist != 0 || fpp.keepDistance) {
		return g_game().map.getPathMatchingCond(getCreature(), targetPos, dirList, FrozenPathingConditionCall(targetPos), fpp);
	}
	return g_game().map.getPathMatching(getCreature(), targetPos, dirList, FrozenPathingConditionCall(targetPos), fpp);
}

bool Creature::getPathTo(const Position &targetPos, std::vector<Direction> &dirList, int32_t minTargetDist, int32_t maxTargetDist, bool fullPathSearch /*= true*/, bool clearSight /*= true*/, int32_t maxSearchDist /*= 7*/) {
	FindPathParams fpp;
	fpp.fullPathSearch = fullPathSearch;
	fpp.maxSearchDist = maxSearchDist;
	fpp.clearSight = clearSight;
	fpp.minTargetDist = minTargetDist;
	fpp.maxTargetDist = maxTargetDist;
	return getPathTo(targetPos, dirList, fpp);
}

void Creature::turnToCreature(const std::shared_ptr<Creature> &creature) {
	const Position &creaturePos = creature->getPosition();
	const auto dx = Position::getOffsetX(position, creaturePos);
	const auto dy = Position::getOffsetY(position, creaturePos);

	float tan;
	if (dx != 0) {
		tan = static_cast<float>(dy) / dx;
	} else {
		tan = 10;
	}

	Direction dir;
	if (std::abs(tan) < 1) {
		if (dx > 0) {
			dir = DIRECTION_WEST;
		} else {
			dir = DIRECTION_EAST;
		}
	} else {
		if (dy > 0) {
			dir = DIRECTION_NORTH;
		} else {
			dir = DIRECTION_SOUTH;
		}
	}
	g_game().internalCreatureTurn(static_self_cast<Creature>(), dir);
}

bool Creature::isLostSummon() {
	if (!isSummon()) {
		return false;
	}
	const Position &masterPosition = getMaster()->getPosition();
	return std::max<int32_t>(Position::getDistanceX(getPosition(), masterPosition), Position::getDistanceY(getPosition(), masterPosition)) > 30;
}

void Creature::handleLostSummon(bool teleportSummons) {
	if (teleportSummons) {
		g_game().internalTeleport(static_self_cast<Creature>(), getMaster()->getPosition(), true);
	} else {
		g_game().removeCreature(static_self_cast<Creature>(), true);
	}
	g_game().addMagicEffect(getPosition(), CONST_ME_POFF);
}

double_t Creature::getReflectPercent(CombatType_t combatType, bool useCharges /*= false*/) const {
	try {
		return reflectPercent.at(combatTypeToIndex(combatType));
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in getReflectPercent: {}", e.what());
	}
	return 0;
}

void Creature::setReflectPercent(CombatType_t combatType, int32_t value) {
	try {
		reflectPercent.at(combatTypeToIndex(combatType)) = std::max(0, reflectPercent.at(combatTypeToIndex(combatType)) + value);
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in setReflectPercent: {}", e.what());
	}
}

int32_t Creature::getReflectFlat(CombatType_t combatType, bool useCharges /* = false*/) const {
	try {
		return reflectFlat.at(combatTypeToIndex(combatType));
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in getReflectFlat: {}", e.what());
	}
	return 0;
}

void Creature::setReflectFlat(CombatType_t combatType, int32_t value) {
	try {
		reflectFlat.at(combatTypeToIndex(combatType)) = std::max(0, reflectFlat.at(combatTypeToIndex(combatType)) + value);
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in setReflectFlat: {}", e.what());
	}
}

int32_t Creature::getAbsorbFlat(CombatType_t combat) const {
	try {
		return absorbFlat.at(combatTypeToIndex(combat));
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in getAbsorbFlat: {}", e.what());
	}
	return 0;
}

void Creature::setAbsorbFlat(CombatType_t combat, int32_t value) {
	try {
		absorbFlat.at(combatTypeToIndex(combat)) += value;
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in setAbsorbFlat: {}", e.what());
	}
}

int32_t Creature::getAbsorbPercent(CombatType_t combat) const {
	try {
		return absorbPercent.at(combatTypeToIndex(combat));
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in getAbsorbPercent: {}", e.what());
	}
	return 0;
}

void Creature::setAbsorbPercent(CombatType_t combat, int32_t value) {
	try {
		absorbPercent.at(combatTypeToIndex(combat)) += value;
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in setAbsorbPercent: {}", e.what());
	}
}

int32_t Creature::getIncreasePercent(CombatType_t combat) const {
	try {
		return increasePercent.at(combatTypeToIndex(combat));
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in getIncreasePercent: {}", e.what());
	}
	return 0;
}

void Creature::setIncreasePercent(CombatType_t combat, int32_t value) {
	try {
		increasePercent.at(combatTypeToIndex(combat)) += value;
	} catch (const std::out_of_range &e) {
		g_logger().error("Index is out of range in setIncreasePercent: {}", e.what());
	}
}

std::unordered_set<std::shared_ptr<Zone>> Creature::getZones() {
	if (const auto &tile = getTile()) {
		return tile->getZones();
	}
	return {};
}

void Creature::iconChanged() {
	const auto &tile = getTile();
	if (!tile) {
		return;
	}

	for (const auto &spectator : Spectators().find<Player>(tile->getPosition(), true)) {
		spectator->getPlayer()->sendCreatureIcon(getCreature());
	}
}

void Creature::enqueueAsyncTask(std::weak_ptr<Creature> self, uint32_t creatureId, bool playerVisible) {
	const auto bucketIndex = getCreatureAsyncTaskBucketIndex(creatureId);
	auto &bucket = getCreatureAsyncTaskBuckets(playerVisible)[bucketIndex];

	bool shouldSchedule = false;
	{
		std::scoped_lock lock(bucket.mutex);
		bucket.creatures.emplace_back(std::move(self));
		if (!bucket.scheduled) {
			bucket.scheduled = true;
			shouldSchedule = true;
		}
	}

	if (shouldSchedule) {
		const bool accepted = g_dispatcher().addCreatureAsyncEvent([bucketIndex, playerVisible] {
			Creature::processAsyncTaskBucket(bucketIndex, playerVisible);
		},
		                                                           getCreatureAsyncTaskLane(playerVisible));
		if (!accepted) {
			rollbackAsyncTaskBucket(bucketIndex, playerVisible);
		}
	}
}

void Creature::processAsyncTaskBucket(size_t bucketIndex, bool playerVisible) {
	const auto startedAt = Task::Clock::now();
	const auto limits = g_dispatcher().getCreatureAsyncSliceLimits(playerVisible);
	const auto deadline = startedAt + limits.maxRuntime;
	const auto batchLimit = limits.tasksPerBucket;
	auto &bucket = getCreatureAsyncTaskBuckets(playerVisible)[bucketIndex];

	static thread_local std::vector<std::weak_ptr<Creature>> pendingCreatures;
	pendingCreatures.clear();

	bool shouldReschedule = false;
	{
		std::scoped_lock lock(bucket.mutex);
		// Keep creature async work in bounded slices so Serial dispatcher tasks
		// such as login challenge and connection close cannot starve behind a
		// large monster movement batch.
		const auto batchSize = std::min(bucket.creatures.size(), batchLimit);
		pendingCreatures.reserve(batchSize);
		for (size_t i = 0; i < batchSize; ++i) {
			pendingCreatures.emplace_back(std::move(bucket.creatures.front()));
			bucket.creatures.pop_front();
		}
		shouldReschedule = !bucket.creatures.empty();
		bucket.scheduled = shouldReschedule;
	}

	size_t consumedCreatures = 0;
	size_t processedCreatures = 0;
	while (consumedCreatures < pendingCreatures.size()) {
		if (consumedCreatures > 0 && Task::Clock::now() >= deadline) {
			break;
		}

		auto &weakCreature = pendingCreatures[consumedCreatures++];
		if (const auto &creature = weakCreature.lock()) {
			if (!playerVisible && creature->isPlayerVisibleForScheduling()) {
				enqueueAsyncTask(weakCreature, creature->getID(), true);
				continue;
			}
			++processedCreatures;
			creature->executeAsyncTasks();
		}
	}

	size_t requeuedCreatures = 0;
	if (consumedCreatures < pendingCreatures.size()) {
		std::scoped_lock lock(bucket.mutex);
		requeuedCreatures = DispatcherPolicy::requeueUnprocessed(bucket.creatures, pendingCreatures, consumedCreatures);
		if (!bucket.scheduled) {
			bucket.scheduled = true;
			shouldReschedule = true;
		}
	}

	pendingCreatures.clear();

	if (shouldReschedule) {
		const bool accepted = g_dispatcher().addCreatureAsyncEvent([bucketIndex, playerVisible] {
			Creature::processAsyncTaskBucket(bucketIndex, playerVisible);
		},
		                                                           getCreatureAsyncTaskLane(playerVisible));
		if (!accepted) {
			rollbackAsyncTaskBucket(bucketIndex, playerVisible);
		}
	}

	g_dispatcher().observeInternalWork(
		DispatcherInternalWork::CreatureAsyncBucket,
		processedCreatures,
		std::chrono::duration_cast<std::chrono::microseconds>(Task::Clock::now() - startedAt)
	);
	if (requeuedCreatures > 0) {
		g_dispatcher().observeInternalWork(DispatcherInternalWork::CreatureAsyncRequeue, requeuedCreatures, std::chrono::microseconds::zero());
	}
}

void Creature::rollbackAsyncTaskBucket(size_t bucketIndex, bool playerVisible) {
	auto &bucket = getCreatureAsyncTaskBuckets(playerVisible)[bucketIndex];
	std::deque<std::weak_ptr<Creature>> rejectedCreatures;
	{
		std::scoped_lock lock(bucket.mutex);
		bucket.scheduled = false;
		rejectedCreatures.swap(bucket.creatures);
	}

	for (const auto &weakCreature : rejectedCreatures) {
		if (const auto &creature = weakCreature.lock()) {
			creature->setAsyncTaskFlag(AsyncTaskRunning, false);
		}
	}
}

void Creature::executeAsyncTasks() {
	std::vector<std::function<void()>> currentTasks;
	currentTasks.swap(asyncTasks);

	const uint8_t currentFlags = m_flagAsyncTask & ~AsyncTaskRunning;
	m_deferredAsyncTaskFlags = 0;
	m_isExecutingAsyncTasks = true;

	if (!isRemoved() && isAlive()) {
		for (auto &task : currentTasks) {
			task();
		}

		m_flagAsyncTask = AsyncTaskRunning | currentFlags;
		if ((currentFlags & Pathfinder) != 0) {
			goToFollowCreature();
		}

		onExecuteAsyncTasks();
	}

	m_isExecutingAsyncTasks = false;
	currentTasks.clear();
	if (asyncTasks.empty()) {
		asyncTasks.swap(currentTasks);
	}

	const uint8_t deferredFlags = m_deferredAsyncTaskFlags;
	m_deferredAsyncTaskFlags = 0;
	m_flagAsyncTask = deferredFlags;

	if (!asyncTasks.empty() || deferredFlags != 0) {
		sendAsyncTasks();
	} else {
		m_flagAsyncTask = 0;
	}
}

void Creature::sendAsyncTasks() {
	if (hasAsyncTaskFlag(AsyncTaskRunning)) {
		return;
	}

	m_flagAsyncTask |= AsyncTaskRunning;
	enqueueAsyncTask(std::weak_ptr<Creature>(getCreature()), getID(), isPlayerVisibleForScheduling());
}

bool Creature::safeCall(std::function<void(void)> &&action) const {
	if (g_dispatcher().context().isBarrierParallel()) {
		const auto continuationLane = barrierContinuationLane(g_dispatcher().context().getLane());
		return g_dispatcher().addEvent([weak_self = std::weak_ptr<const Creature>(static_self_cast<Creature>()), action = std::move(action)] {
			if (const auto self = weak_self.lock()) {
				if (!self->isInternalRemoved) {
					action();
				}
			}
		},
		                               g_dispatcher().context().getName(), 0, continuationLane);
	}
	if (isInternalRemoved) {
		return false;
	}

	action();
	return true;
}

void Creature::setCombatDamage(const CombatDamage &damage) {
	m_combatDamage = damage;
}

CombatDamage Creature::getCombatDamage() const {
	return m_combatDamage;
}

void Creature::attachEffectById(uint16_t id) {
	auto it = std::ranges::find(attachedEffectList, id);
	if (it != attachedEffectList.end()) {
		return;
	}
	attachedEffectList.push_back(id);
	g_game().sendAttachedEffect(static_self_cast<Creature>(), id);
}

void Creature::detachEffectById(uint16_t id) {
	auto it = std::ranges::find(attachedEffectList, id);
	if (it == attachedEffectList.end()) {
		return;
	}
	attachedEffectList.erase(it);
	g_game().sendDetachEffect(static_self_cast<Creature>(), id);
}
