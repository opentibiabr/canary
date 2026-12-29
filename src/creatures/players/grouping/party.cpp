/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/grouping/party.hpp"

#include "config/configmanager.hpp"
#include "creatures/creature.hpp"
#include "creatures/interactions/chat/chat.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "creatures/players/components/wheel/player_wheel.hpp"
#include "game/game.hpp"
#include "game/movement/position.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "lua/creature/events.hpp"

uint32_t Party::nextNumber() {
	static uint32_t lastNumber = 0;
	return ++lastNumber;
}

std::shared_ptr<Party> Party::create(const std::shared_ptr<Player> &leader) {
	auto party = std::make_shared<Party>();
	party->m_leader = leader;
	if (leader->getPlayerVocationEnum() == VOCATION_MONK_CIP && leader->wheel().getInstant(WheelInstant_t::GUIDING_PRESENCE)) {
		party->m_mantraHolder = leader;
	}
	leader->setParty(party);
	if (g_configManager().getBoolean(PARTY_AUTO_SHARE_EXPERIENCE)) {
		party->setSharedExperience(leader, true);
	}
	return party;
}

std::shared_ptr<Party> Party::getParty() {
	return static_self_cast<Party>();
}

std::shared_ptr<Player> Party::getLeader() const {
	return m_leader.lock();
}

std::shared_ptr<Player> Party::getMantraHolder() const {
	return m_mantraHolder.lock();
}

std::vector<std::shared_ptr<Player>> Party::getPlayers() const {
	std::vector<std::shared_ptr<Player>> players;
	players.reserve(memberList.size() + 1);
	for (const auto &member : memberList) {
		if (member) {
			players.push_back(member);
		}
	}
	if (const auto &leader = getLeader()) {
		players.push_back(leader);
	}
	return players;
}

std::vector<std::shared_ptr<Player>> Party::getMembers() {
	return memberList;
}

std::vector<std::shared_ptr<Player>> Party::getInvitees() {
	return inviteList;
}

size_t Party::getMemberCount() const {
	return memberList.size();
}

size_t Party::getInvitationCount() const {
	return inviteList.size();
}

uint8_t Party::getUniqueVocationsCount() const {
	std::unordered_set<uint8_t> uniqueVocations;

	for (const auto &player : getPlayers()) {
		if (uniqueVocations.size() >= 4) {
			break;
		}

		const auto &vocation = player->getVocation();
		if (!vocation) {
			continue;
		}

		uniqueVocations.insert(vocation->getBaseId());
	}

	return uniqueVocations.size();
}

void Party::disband() {
	if (!g_events().eventPartyOnDisband(getParty())) {
		return;
	}

	if (!g_callbacks().checkCallback(EventCallback_t::partyOnDisband, getParty())) {
		return;
	}

	const auto &currentLeader = getLeader();

	// The players can be the last owners of the party, and they release it below.
	const auto self = getParty();
	g_chat().deletePartyChannel(m_number);

	m_leader.reset();
	m_mantraHolder.reset();

	if (currentLeader) {
		const int32_t previousMantraBuff = currentLeader->getBuff(BUFF_MANTRA);
		currentLeader->resetBuff(BUFF_MANTRA);
		if (previousMantraBuff != currentLeader->getBuff(BUFF_MANTRA)) {
			currentLeader->sendSkills();
		}
		currentLeader->setParty(nullptr);
		currentLeader->sendClosePrivate(CHANNEL_PARTY);
		g_game().updatePlayerShield(currentLeader);
		g_game().updatePlayerHelpers(currentLeader);
		currentLeader->sendCreatureSkull(currentLeader);
		currentLeader->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, "Your party has been disbanded.");
	}

	for (const auto &invitee : getInvitees()) {
		if (!invitee) {
			continue;
		}

		invitee->removePartyInvitation(getParty());
		if (currentLeader) {
			currentLeader->sendCreatureShield(invitee);
		}
	}
	inviteList.clear();

	const auto &members = getMembers();
	for (const auto &member : members) {
		if (!member) {
			continue;
		}

		const int32_t previousMantraBuff = member->getBuff(BUFF_MANTRA);
		member->resetBuff(BUFF_MANTRA);
		if (previousMantraBuff != member->getBuff(BUFF_MANTRA)) {
			member->sendSkills();
		}
		member->setParty(nullptr);
		member->sendClosePrivate(CHANNEL_PARTY);
		member->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, "Your party has been disbanded.");
	}

	for (const auto &member : members) {
		if (!member) {
			continue;
		}

		g_game().updatePlayerShield(member);

		for (const auto &otherMember : members) {
			if (!otherMember) {
				continue;
			}

			otherMember->sendCreatureSkull(member);
		}

		if (currentLeader) {
			member->sendCreatureSkull(currentLeader);
			currentLeader->sendCreatureSkull(member);
		}
		g_game().updatePlayerHelpers(member);
	}
	memberList.clear();
	membersData.clear();
}

bool Party::leaveParty(const std::shared_ptr<Player> &player, bool forceRemove /* = false */) {
	if (!player) {
		return false;
	}

	const auto &leader = getLeader();
	if (!leader) {
		return false;
	}

	if (player->getParty().get() != this && leader != player) {
		return false;
	}

	bool canRemove = g_events().eventPartyOnLeave(getParty(), player);
	if (!forceRemove && !canRemove) {
		return false;
	}

	if (!g_callbacks().checkCallback(EventCallback_t::partyOnLeave, getParty(), player)) {
		return false;
	}

	// The player can be the last owner of the party, and releases it below.
	const auto self = getParty();

	bool missingLeader = false;
	if (leader == player) {
		if (!memberList.empty()) {
			if (memberList.size() == 1 && inviteList.empty()) {
				missingLeader = true;
			} else {
				auto newLeader = memberList.front();
				while (!newLeader) {
					const auto eraseIt = memberList.erase(memberList.begin());
					if (eraseIt == memberList.end()) {
						missingLeader = true;
						break;
					}
					newLeader = *eraseIt;
				}
				if (newLeader) {
					passPartyLeadership(newLeader);
				}
			}
		} else {
			missingLeader = true;
		}
	}

	// since we already passed the leadership, we remove the player from the list
	const bool removedMember = std::erase(memberList, player) > 0;
	if (!removedMember && leader != player) {
		return false;
	}

	// The channel is found through the party of the player, so it is closed first.
	player->sendClosePrivate(CHANNEL_PARTY);
	player->setParty(nullptr);
	g_game().updatePlayerShield(player);
	g_game().updatePlayerHelpers(player);

	for (const auto &member : getMembers()) {
		member->sendCreatureSkull(player);
		player->sendPlayerPartyIcons(member);
		member->sendPartyCreatureUpdate(player);
		g_game().updatePlayerHelpers(member);
	}

	player->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, "You have left the party.");

	updateSharedExperience();

	clearPlayerPoints(player);

	std::ostringstream ss;
	ss << player->getName() << " has left the party.";
	broadcastPartyMessage(MESSAGE_PARTY_MANAGEMENT, ss.str());

	const auto &mantraHolder = m_mantraHolder.lock();
	player->resetBuff(BUFF_MANTRA);
	player->sendSkills();
	if (mantraHolder == player) {
		updateMantraHolder();
	}

	if (missingLeader || empty()) {
		disband();
	}

	player->sendCreatureSkull(player);
	leader->sendCreatureSkull(player);
	player->sendPlayerPartyIcons(leader);
	leader->sendPartyCreatureUpdate(player);

	return true;
}

bool Party::passPartyLeadership(const std::shared_ptr<Player> &player) {
	const auto &leader = getLeader();
	if (!leader || !player || leader == player || player->getParty().get() != this) {
		return false;
	}

	// Remove it before to broadcast the message correctly
	if (std::erase(memberList, player) == 0) {
		return false;
	}

	std::ostringstream ss;
	ss << player->getName() << " is now the leader of the party.";
	broadcastPartyMessage(MESSAGE_PARTY_MANAGEMENT, ss.str(), true);

	const auto &oldLeader = leader;
	m_leader = player;

	memberList.insert(memberList.begin(), oldLeader);
	if (oldLeader == m_mantraHolder.lock()) {
		m_mantraHolder.reset();
		updateMantraHolder();
	}

	updateSharedExperience();
	updateTrackerAnalyzer();

	for (const auto &member : getMembers()) {
		member->sendPartyCreatureShield(oldLeader);
		member->sendPartyCreatureShield(player);
	}

	for (const auto &invitee : getInvitees()) {
		invitee->sendCreatureShield(oldLeader);
		invitee->sendCreatureShield(player);
	}

	player->sendPartyCreatureShield(oldLeader);
	player->sendPartyCreatureShield(player);

	player->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, "You are now the leader of the party.");
	return true;
}

void Party::applyGuidingPresence(const std::vector<std::shared_ptr<Player>> &members) {
	const auto &mantraHolder = m_mantraHolder.lock();
	const int32_t sharedMantra = mantraHolder ? std::max(mantraHolder->getMantra(), 0) : 0;
	for (const auto &member : members) {
		if (!member) {
			continue;
		}

		const int32_t previous = member->getBuff(BUFF_MANTRA);

		member->resetBuff(BUFF_MANTRA);

		if (mantraHolder != member && sharedMantra > 0) {
			member->setBuff(BUFF_MANTRA, sharedMantra);
		}

		const int32_t current = member->getBuff(BUFF_MANTRA);
		if (current != previous) {
			member->sendSkills();
		}
	}
}

void Party::updateMantraHolder() {
	auto players = getPlayers();
	m_mantraHolder.reset();

	for (const auto &member : players) {
		if (!member) {
			continue;
		}
		bool playerHasGuidincePresence = member->getPlayerVocationEnum() == VOCATION_MONK_CIP && member->wheel().getInstant(WheelInstant_t::GUIDING_PRESENCE);
		if (!playerHasGuidincePresence) {
			continue;
		}

		const auto currentHolder = m_mantraHolder.lock();
		if (!currentHolder || member->getMantra() > currentHolder->getMantra()) {
			m_mantraHolder = member;
		}
	}

	applyGuidingPresence(players);
}

bool Party::joinParty(const std::shared_ptr<Player> &player) {
	const auto &leader = getLeader();
	if (!leader) {
		return false;
	}

	if (!g_events().eventPartyOnJoin(getParty(), player)) {
		return false;
	}

	if (!g_callbacks().checkCallback(EventCallback_t::partyOnJoin, getParty(), player)) {
		return false;
	}

	if (std::erase(inviteList, player) == 0) {
		return false;
	}

	std::ostringstream ss;
	ss << player->getName() << " has joined the party.";
	broadcastPartyMessage(MESSAGE_PARTY_MANAGEMENT, ss.str());

	player->setParty(getParty());

	g_game().updatePlayerShield(player);

	for (const auto &member : getMembers()) {
		member->sendCreatureSkull(player);
		member->sendPlayerPartyIcons(player);
		player->sendPlayerPartyIcons(member);
	}

	leader->sendCreatureSkull(player);
	player->sendCreatureSkull(player);
	leader->sendPlayerPartyIcons(player);
	player->sendPlayerPartyIcons(leader);

	memberList.emplace_back(player);

	updateMantraHolder();

	g_game().updatePlayerHelpers(player);

	updatePlayerStatus(player);

	player->removePartyInvitation(getParty());
	updateSharedExperience();

	const std::string &leaderName = leader->getName();
	ss.str(std::string());
	ss << "You have joined " << leaderName << "'" << (leaderName.back() == 's' ? "" : "s") << " party. Open the party channel to communicate with your companions.";
	player->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, ss.str());
	updateTrackerAnalyzer();
	return true;
}

bool Party::removeInvite(const std::shared_ptr<Player> &player, bool removeFromPlayer /* = true*/) {
	const auto &leader = getLeader();
	if (!leader) {
		return false;
	}

	if (std::erase(inviteList, player) == 0) {
		return false;
	}

	leader->sendCreatureShield(player);
	player->sendCreatureShield(leader);

	if (removeFromPlayer) {
		player->removePartyInvitation(getParty());
	}

	if (empty()) {
		disband();
	} else {
		for (const auto &member : getMembers()) {
			g_game().updatePlayerHelpers(member);
		}

		g_game().updatePlayerHelpers(leader);
	}

	return true;
}

void Party::revokeInvitation(const std::shared_ptr<Player> &player) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	std::ostringstream ss;
	ss << leader->getName() << " has revoked " << leader->getPossessivePronoun() << " invitation.";
	player->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, ss.str());

	ss.str(std::string());
	ss << "Invitation for " << player->getName() << " has been revoked.";
	leader->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, ss.str());

	removeInvite(player);
}

bool Party::invitePlayer(const std::shared_ptr<Player> &player) {
	const auto &leader = getLeader();
	if (!leader) {
		return false;
	}

	if (isPlayerInvited(player)) {
		return false;
	}

	std::ostringstream ss;
	ss << player->getName() << " has been invited to join the party (Share range: " << getMinLevel() << "-" << getMaxLevel() << ").";

	if (empty()) {
		ss << " Open the party channel to communicate with your members.";
		g_game().updatePlayerShield(leader);
		leader->sendCreatureSkull(leader);
	}

	leader->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, ss.str());

	inviteList.emplace_back(player);

	for (const auto &member : getMembers()) {
		g_game().updatePlayerHelpers(member);
	}

	g_game().updatePlayerHelpers(leader);
	leader->sendCreatureShield(player);
	player->sendCreatureShield(leader);

	player->addPartyInvitation(getParty());

	ss.str(std::string());
	ss << leader->getName() << " has invited you to " << leader->getPossessivePronoun() << " party (Share range: " << getMinLevel() << "-" << getMaxLevel() << ").";
	player->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, ss.str());

	return true;
}

bool Party::isPlayerInvited(const std::shared_ptr<Player> &player) const {
	return std::ranges::find(inviteList, player) != inviteList.end();
}

void Party::updateAllPartyIcons() {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}
	const auto &members = getMembers();
	for (const auto &member : members) {
		for (const auto &otherMember : members) {
			member->sendPartyCreatureShield(otherMember);
		}

		member->sendPartyCreatureShield(leader);
		leader->sendPartyCreatureShield(member);
	}
	leader->sendPartyCreatureShield(leader);
	updateTrackerAnalyzer();
}

void Party::broadcastPartyMessage(MessageClasses msgClass, const std::string &msg, bool sendToInvitations /*= false*/) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}
	for (const auto &member : getMembers()) {
		member->sendTextMessage(msgClass, msg);
	}

	leader->sendTextMessage(msgClass, msg);

	if (sendToInvitations) {
		for (const auto &invitee : getInvitees()) {
			invitee->sendTextMessage(msgClass, msg);
		}
	}
}

bool Party::empty() const {
	return memberList.empty() && inviteList.empty();
}

void Party::updateSharedExperience() {
	if (sharedExpActive) {
		const bool result = getSharedExperienceStatus() == SHAREDEXP_OK;
		if (result != sharedExpEnabled) {
			sharedExpEnabled = result;
			updateAllPartyIcons();
		}
	}
}

const char* Party::getSharedExpReturnMessage(SharedExpStatus_t value) const {
	switch (value) {
		case SHAREDEXP_OK:
			return "Shared Experience is now active.";
		case SHAREDEXP_TOOFARAWAY:
			return "Shared Experience has been activated, but some members of your party are too far away.";
		case SHAREDEXP_LEVELDIFFTOOLARGE:
			return "Shared Experience has been activated, but the level spread of your party is too wide.";
		case SHAREDEXP_MEMBERINACTIVE:
			return "Shared Experience has been activated, but some members of your party are inactive.";
		case SHAREDEXP_EMPTYPARTY:
			return "Shared Experience has been activated, but you are alone in your party.";
		default:
			return "An error occured. Unable to activate shared experience.";
	}
}

bool Party::setSharedExperience(const std::shared_ptr<Player> &player, bool newSharedExpActive, bool silent /*= false*/) {
	const auto &leader = getLeader();
	if (!player || leader != player) {
		return false;
	}

	if (this->sharedExpActive == newSharedExpActive) {
		return true;
	}

	this->sharedExpActive = newSharedExpActive;

	if (newSharedExpActive) {
		const SharedExpStatus_t &sharedExpStatus = getSharedExperienceStatus();
		this->sharedExpEnabled = sharedExpStatus == SHAREDEXP_OK;
		if (!silent) {
			leader->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, getSharedExpReturnMessage(sharedExpStatus));
		}
	} else {
		if (!silent) {
			leader->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, "Shared Experience has been deactivated.");
		}
	}

	updateAllPartyIcons();
	return true;
}

bool Party::isSharedExperienceActive() const {
	return sharedExpActive;
}

bool Party::isSharedExperienceEnabled() const {
	return sharedExpEnabled;
}

void Party::shareExperience(uint64_t experience, const std::shared_ptr<Creature> &target /* = nullptr*/) {
	auto leader = getLeader();
	if (!leader) {
		return;
	}

	uint64_t shareExperience = experience;
	g_events().eventPartyOnShareExperience(getParty(), shareExperience);
	g_callbacks().executeCallback(EventCallback_t::partyOnShareExperience, getParty(), std::ref(shareExperience));

	for (const auto &member : getMembers()) {
		const auto memberStaminaBoost = static_cast<float>(member->getStaminaXpBoost()) / 100;
		member->onGainSharedExperience(shareExperience * memberStaminaBoost, target);
	}
	const auto leaderStaminaBoost = static_cast<float>(leader->getStaminaXpBoost()) / 100;
	leader->onGainSharedExperience(shareExperience * leaderStaminaBoost, target);
}

bool Party::canUseSharedExperience(const std::shared_ptr<Player> &player) {
	return getMemberSharedExperienceStatus(player) == SHAREDEXP_OK;
}

SharedExpStatus_t Party::getMemberSharedExperienceStatus(const std::shared_ptr<Player> &player) {
	const auto &leader = getLeader();
	if (!leader) {
		return SHAREDEXP_EMPTYPARTY;
	}
	if (memberList.empty()) {
		return SHAREDEXP_EMPTYPARTY;
	}

	const uint32_t minLevel = getMinLevel();
	if (player->getLevel() < minLevel) {
		return SHAREDEXP_LEVELDIFFTOOLARGE;
	}

	if (!Position::areInRange<30, 30, 1>(leader->getPosition(), player->getPosition())) {
		return SHAREDEXP_TOOFARAWAY;
	}

	if (!player->hasFlag(PlayerFlags_t::NotGainInFight)) {
		if (!isPlayerActive(player)) {
			return SHAREDEXP_MEMBERINACTIVE;
		}
	}
	return SHAREDEXP_OK;
}

float Party::shareRangeMultiplier() const {
	return g_configManager().getFloat(PARTY_SHARE_RANGE_MULTIPLIER);
}

uint32_t Party::getHighestLevel() {
	const auto &leader = getLeader();
	if (!leader) {
		return 0;
	}

	uint32_t highestLevel = leader->getLevel();
	for (const auto &member : getMembers()) {
		if (member->getLevel() > highestLevel) {
			highestLevel = member->getLevel();
		}
	}
	return highestLevel;
}

uint32_t Party::getMinLevel() {
	return static_cast<uint32_t>(std::ceil(static_cast<float>(getHighestLevel()) / shareRangeMultiplier()));
}

uint32_t Party::getLowestLevel() {
	const auto &leader = getLeader();
	if (!leader) {
		return 0;
	}
	uint32_t lowestLevel = leader->getLevel();
	for (const auto &member : getMembers()) {
		if (member->getLevel() < lowestLevel) {
			lowestLevel = member->getLevel();
		}
	}
	return lowestLevel;
}

uint32_t Party::getMaxLevel() {
	return static_cast<uint32_t>(std::floor(static_cast<float>(getLowestLevel()) * shareRangeMultiplier()));
}

bool Party::isPlayerActive(const std::shared_ptr<Player> &player) {
	auto it = ticksMap.find(player->getID());
	if (it == ticksMap.end()) {
		return false;
	}
	const uint64_t timeDiff = OTSYS_TIME() - it->second;
	return timeDiff <= 2 * 60 * 1000;
}

SharedExpStatus_t Party::getSharedExperienceStatus() {
	const auto &leader = getLeader();
	if (!leader) {
		return SHAREDEXP_EMPTYPARTY;
	}
	const SharedExpStatus_t &leaderStatus = getMemberSharedExperienceStatus(leader);
	if (leaderStatus != SHAREDEXP_OK) {
		return leaderStatus;
	}

	for (const auto &member : getMembers()) {
		const SharedExpStatus_t &memberStatus = getMemberSharedExperienceStatus(member);
		if (memberStatus != SHAREDEXP_OK) {
			return memberStatus;
		}
	}
	return SHAREDEXP_OK;
}

void Party::updatePlayerTicks(const std::shared_ptr<Player> &player, uint32_t points) {
	if (points != 0 && !player->hasFlag(PlayerFlags_t::NotGainInFight)) {
		ticksMap[player->getID()] = OTSYS_TIME();
		updateSharedExperience();
	}
}

void Party::clearPlayerPoints(const std::shared_ptr<Player> &player) {
	auto it = ticksMap.find(player->getID());
	if (it != ticksMap.end()) {
		ticksMap.erase(it);
		updateSharedExperience();
	}
}

bool Party::canOpenCorpse(uint32_t ownerId) const {
	const auto &leader = getLeader();
	if (!leader) {
		return false;
	}

	if (const auto &player = g_game().getPlayerByID(ownerId)) {
		return leader->getID() == ownerId || player->getParty().get() == this;
	}
	return false;
}

void Party::showPlayerStatus(const std::shared_ptr<Player> &player, const std::shared_ptr<Player> &member, bool showStatus) const {
	player->sendPartyCreatureShowStatus(member, showStatus);
	member->sendPartyCreatureShowStatus(player, showStatus);
	if (showStatus) {
		for (const auto &summon : member->getSummons()) {
			player->sendPartyCreatureShowStatus(summon, showStatus);
			player->sendPartyCreatureHealth(summon, std::ceil((static_cast<double>(summon->getHealth()) / std::max<int32_t>(summon->getMaxHealth(), 1)) * 100));
		}
		for (const auto &summon : player->getSummons()) {
			member->sendPartyCreatureShowStatus(summon, showStatus);
			member->sendPartyCreatureHealth(summon, std::ceil((static_cast<double>(summon->getHealth()) / std::max<int32_t>(summon->getMaxHealth(), 1)) * 100));
		}
		player->sendPartyCreatureHealth(member, std::ceil((static_cast<double>(member->getHealth()) / std::max<int32_t>(member->getMaxHealth(), 1)) * 100));
		member->sendPartyCreatureHealth(player, std::ceil((static_cast<double>(player->getHealth()) / std::max<int32_t>(player->getMaxHealth(), 1)) * 100));
		player->sendPartyPlayerMana(member, std::ceil((static_cast<double>(member->getMana()) / std::max<int32_t>(member->getMaxMana(), 1)) * 100));
		member->sendPartyPlayerMana(player, std::ceil((static_cast<double>(player->getMana()) / std::max<int32_t>(player->getMaxMana(), 1)) * 100));
	} else {
		for (const auto &summon : player->getSummons()) {
			member->sendPartyCreatureShowStatus(summon, showStatus);
		}
		for (const auto &summon : member->getSummons()) {
			player->sendPartyCreatureShowStatus(summon, showStatus);
		}
	}
}

void Party::updatePlayerStatus(const std::shared_ptr<Player> &player) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	const int32_t maxDistance = g_configManager().getNumber(PARTY_LIST_MAX_DISTANCE);
	for (const auto &member : getMembers()) {
		const bool condition = (maxDistance == 0 || (Position::getDistanceX(player->getPosition(), member->getPosition()) <= maxDistance && Position::getDistanceY(player->getPosition(), member->getPosition()) <= maxDistance));
		if (condition) {
			showPlayerStatus(player, member, true);
		} else {
			showPlayerStatus(player, member, false);
		}
	}
	const bool condition = (maxDistance == 0 || (Position::getDistanceX(player->getPosition(), leader->getPosition()) <= maxDistance && Position::getDistanceY(player->getPosition(), leader->getPosition()) <= maxDistance));
	if (condition) {
		showPlayerStatus(player, leader, true);
	} else {
		showPlayerStatus(player, leader, false);
	}
}

void Party::updatePlayerStatus(const std::shared_ptr<Player> &player, const Position &oldPos, const Position &newPos) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	const int32_t maxDistance = g_configManager().getNumber(PARTY_LIST_MAX_DISTANCE);
	if (maxDistance != 0) {
		for (const auto &member : getMembers()) {
			const bool condition1 = Position::getDistanceX(oldPos, member->getPosition()) <= maxDistance && Position::getDistanceY(oldPos, member->getPosition()) <= maxDistance;
			const bool condition2 = Position::getDistanceX(newPos, member->getPosition()) <= maxDistance && Position::getDistanceY(newPos, member->getPosition()) <= maxDistance;
			if (condition1 && !condition2) {
				showPlayerStatus(player, member, false);
			} else if (!condition1 && condition2) {
				showPlayerStatus(player, member, true);
			}
		}

		const bool condition1 = Position::getDistanceX(oldPos, leader->getPosition()) <= maxDistance && Position::getDistanceY(oldPos, leader->getPosition()) <= maxDistance;
		const bool condition2 = Position::getDistanceX(newPos, leader->getPosition()) <= maxDistance && Position::getDistanceY(newPos, leader->getPosition()) <= maxDistance;
		if (condition1 && !condition2) {
			showPlayerStatus(player, leader, false);
		} else if (!condition1 && condition2) {
			showPlayerStatus(player, leader, true);
		}
	}
}

void Party::updatePlayerHealth(const std::shared_ptr<Player> &player, const std::shared_ptr<Creature> &target, uint8_t healthPercent) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	const int32_t maxDistance = g_configManager().getNumber(PARTY_LIST_MAX_DISTANCE);
	const auto playerPosition = player->getPosition();
	const auto leaderPosition = leader->getPosition();
	for (const auto &member : getMembers()) {
		auto memberPosition = member->getPosition();
		const bool condition = (maxDistance == 0 || (Position::getDistanceX(playerPosition, memberPosition) <= maxDistance && Position::getDistanceY(playerPosition, memberPosition) <= maxDistance));
		if (condition) {
			member->sendPartyCreatureHealth(target, healthPercent);
		}
	}
	const bool condition = (maxDistance == 0 || (Position::getDistanceX(playerPosition, leaderPosition) <= maxDistance && Position::getDistanceY(playerPosition, leaderPosition) <= maxDistance));
	if (condition) {
		leader->sendPartyCreatureHealth(target, healthPercent);
	}
}

void Party::updatePlayerMana(const std::shared_ptr<Player> &player, uint8_t manaPercent) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	const int32_t maxDistance = g_configManager().getNumber(PARTY_LIST_MAX_DISTANCE);
	for (const auto &member : getMembers()) {
		const bool condition = (maxDistance == 0 || (Position::getDistanceX(player->getPosition(), member->getPosition()) <= maxDistance && Position::getDistanceY(player->getPosition(), member->getPosition()) <= maxDistance));
		if (condition) {
			member->sendPartyPlayerMana(player, manaPercent);
		}
	}
	const bool condition = (maxDistance == 0 || (Position::getDistanceX(player->getPosition(), leader->getPosition()) <= maxDistance && Position::getDistanceY(player->getPosition(), leader->getPosition()) <= maxDistance));
	if (condition) {
		leader->sendPartyPlayerMana(player, manaPercent);
	}
}

void Party::updatePlayerVocation(const std::shared_ptr<Player> &player) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	const int32_t maxDistance = g_configManager().getNumber(PARTY_LIST_MAX_DISTANCE);
	for (const auto &member : getMembers()) {
		const bool condition = (maxDistance == 0 || (Position::getDistanceX(player->getPosition(), member->getPosition()) <= maxDistance && Position::getDistanceY(player->getPosition(), member->getPosition()) <= maxDistance));
		if (condition) {
			member->sendPartyPlayerVocation(player);
		}
	}
	const bool condition = (maxDistance == 0 || (Position::getDistanceX(player->getPosition(), leader->getPosition()) <= maxDistance && Position::getDistanceY(player->getPosition(), leader->getPosition()) <= maxDistance));
	if (condition) {
		leader->sendPartyPlayerVocation(player);
	}
}

void Party::updateTrackerAnalyzer() {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	for (const auto &member : getMembers()) {
		member->updatePartyTrackerAnalyzer();
	}

	leader->updatePartyTrackerAnalyzer();
}

void Party::addPlayerLoot(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	std::shared_ptr<PartyAnalyzer> playerAnalyzer = getPlayerPartyAnalyzerStruct(player->getID());
	if (!playerAnalyzer) {
		playerAnalyzer = std::make_shared<PartyAnalyzer>(player->getID(), player->getName());
		membersData.emplace_back(playerAnalyzer);
	}

	uint32_t count = std::max<uint32_t>(1, item->getItemCount());
	const AnalyzerItemKey key(item->getID(), item->getTier());
	const auto [lootIt, lootInserted] = playerAnalyzer->lootMap.emplace(key, count);
	if (!lootInserted) {
		lootIt->second += count;
	}

	if (priceType == LEADER_PRICE) {
		playerAnalyzer->lootPrice += leader->getItemCustomPrice(item->getID()) * count;
	} else {
		uint64_t averagePrice = g_game().getItemMarketAveragePrice(item->getID(), item->getTier());
		if (averagePrice > 0) {
			playerAnalyzer->lootPrice += averagePrice * count;
		} else {
			const std::map<uint16_t, uint64_t> itemMap { { item->getID(), count } };
			playerAnalyzer->lootPrice += g_game().getItemMarketPrice(itemMap, false);
		}
	}
	updateTrackerAnalyzer();
}

void Party::addPlayerSupply(const std::shared_ptr<Player> &player, const std::shared_ptr<Item> &item) {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	std::shared_ptr<PartyAnalyzer> playerAnalyzer = getPlayerPartyAnalyzerStruct(player->getID());
	if (!playerAnalyzer) {
		playerAnalyzer = std::make_shared<PartyAnalyzer>(player->getID(), player->getName());
		membersData.emplace_back(playerAnalyzer);
	}

	const AnalyzerItemKey key(item->getID(), item->getTier());
	const auto [supplyIt, supplyInserted] = playerAnalyzer->supplyMap.emplace(key, 1);
	if (!supplyInserted) {
		supplyIt->second += 1;
	}

	if (priceType == LEADER_PRICE) {
		playerAnalyzer->supplyPrice += leader->getItemCustomPrice(item->getID(), true);
	} else {
		uint64_t averagePrice = g_game().getItemMarketAveragePrice(item->getID(), item->getTier());
		if (averagePrice > 0) {
			playerAnalyzer->supplyPrice += averagePrice;
		} else {
			const std::map<uint16_t, uint64_t> itemMap { { item->getID(), 1 } };
			playerAnalyzer->supplyPrice += g_game().getItemMarketPrice(itemMap, true);
		}
	}
	updateTrackerAnalyzer();
}

void Party::addPlayerDamage(const std::shared_ptr<Player> &player, uint64_t amount) {
	std::shared_ptr<PartyAnalyzer> playerAnalyzer = getPlayerPartyAnalyzerStruct(player->getID());
	if (!playerAnalyzer) {
		playerAnalyzer = std::make_shared<PartyAnalyzer>(player->getID(), player->getName());
		membersData.emplace_back(playerAnalyzer);
	}

	playerAnalyzer->damage += amount;
	updateTrackerAnalyzer();
}

void Party::addPlayerHealing(const std::shared_ptr<Player> &player, uint64_t amount) {
	std::shared_ptr<PartyAnalyzer> playerAnalyzer = getPlayerPartyAnalyzerStruct(player->getID());
	if (!playerAnalyzer) {
		playerAnalyzer = std::make_shared<PartyAnalyzer>(player->getID(), player->getName());
		membersData.emplace_back(playerAnalyzer);
	}

	playerAnalyzer->healing += amount;
	updateTrackerAnalyzer();
}

void Party::switchAnalyzerPriceType() {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	priceType = priceType == LEADER_PRICE ? MARKET_PRICE : LEADER_PRICE;
	reloadPrices();
	updateTrackerAnalyzer();
}

void Party::resetAnalyzer() {
	trackerTime = time(nullptr);
	membersData.clear();
	updateTrackerAnalyzer();
}

void Party::reloadPrices() const {
	const auto &leader = getLeader();
	if (!leader) {
		return;
	}

	const auto sumMarketPrice = [](const std::map<AnalyzerItemKey, uint64_t> &itemMap, bool buyPrice) {
		uint64_t total = 0;
		for (const auto &[key, amount] : itemMap) {
			auto averagePrice = g_game().getItemMarketAveragePrice(key.itemId, key.tier);
			if (averagePrice > 0) {
				total += averagePrice * amount;
				continue;
			}

			const std::map<uint16_t, uint64_t> singleItemMap { { key.itemId, amount } };
			total += g_game().getItemMarketPrice(singleItemMap, buyPrice);
		}
		return total;
	};

	const auto sumLeaderPrice = [&leader](const std::map<AnalyzerItemKey, uint64_t> &itemMap, bool supplyPrice) {
		uint64_t total = 0;
		for (const auto &[key, amount] : itemMap) {
			total += leader->getItemCustomPrice(key.itemId, supplyPrice) * amount;
		}
		return total;
	};

	for (const auto &analyzer : membersData) {
		if (priceType == MARKET_PRICE) {
			analyzer->lootPrice = sumMarketPrice(analyzer->lootMap, false);
			analyzer->supplyPrice = sumMarketPrice(analyzer->supplyMap, true);
		} else {
			analyzer->lootPrice = sumLeaderPrice(analyzer->lootMap, false);
			analyzer->supplyPrice = sumLeaderPrice(analyzer->supplyMap, true);
		}
	}
}

std::shared_ptr<PartyAnalyzer> Party::getPlayerPartyAnalyzerStruct(uint32_t playerId) const {
	if (auto it = std::ranges::find_if(membersData, [playerId](const std::shared_ptr<PartyAnalyzer> &preyIt) {
			return preyIt->id == playerId;
		});
	    it != membersData.end()) {
		return *it;
	}

	return nullptr;
}

uint32_t Party::getAnalyzerTimeNow() const {
	return static_cast<uint32_t>(time(nullptr) - trackerTime);
}
