/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/interactions/chat/chat_channel.hpp"

#include "creatures/creatures_definitions.hpp"
#include "creatures/interactions/chat/channel_presence.hpp"
#include "creatures/players/grouping/guild.hpp"
#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <string_view>
	#include <utility>

	#include <fmt/format.h>
#endif

namespace {
	// Enough for the client to receive the open channel first.
	constexpr uint32_t guildMotdDelay = 150;

	[[nodiscard]] bool hasGuildMotd(const Player &player) {
		const auto guild = player.getGuild();
		return guild && !guild->getMotd().empty();
	}

	// Takes only the id, because the player can leave the game before the message.
	void scheduleGuildMotd(uint32_t playerId) {
		const auto sendMotd = [playerId] { g_game().sendGuildMotd(playerId); };
		g_dispatcher().scheduleEvent(guildMotdDelay, sendMotd, "Game::sendGuildMotd");
	}
}

ChatChannel::ChatChannel(const ChannelKey &key, std::string name, ChannelPresence &presence) :
	m_key(key),
	m_id(getChannelRule(key.kind).sharedId.value_or(static_cast<uint16_t>(key.number))),
	m_name(std::move(name)),
	m_presence(presence) {
	if (getChannelRule(key.kind).hasOwner) {
		m_ownership.emplace();
	}
}

void ChatChannel::tellMembers(const auto &tell) const {
	for (const auto &[memberId, member] : m_members) {
		tell(*member);
	}
}

void ChatChannel::announce(const Player &player, ChannelEvent_t event) const {
	if (m_isPublic) {
		return;
	}
	tellMembers([this, &player, event](Player &member) { member.sendChannelEvent(m_id, player.getName(), event); });
}

bool ChatChannel::addUser(const std::shared_ptr<Player> &player) {
	if (hasUser(player) || !m_script.onJoin(player, m_name)) {
		return false;
	}

	if (getChannelRule(m_key.kind).showsGuildMotd && hasGuildMotd(*player)) {
		scheduleGuildMotd(player->getID());
	}

	announce(*player, CHANNELEVENT_JOIN);
	m_members.insert_or_assign(player->getID(), player);
	m_presence.add(player->getGUID(), m_key, ChannelTie::Member);
	return true;
}

bool ChatChannel::removeUser(const std::shared_ptr<Player> &player) {
	if (m_members.erase(player->getID()) == 0) {
		return false;
	}
	m_presence.remove(player->getGUID(), m_key, ChannelTie::Member);
	announce(*player, CHANNELEVENT_LEAVE);
	m_script.onLeave(player, m_name);
	return true;
}

bool ChatChannel::hasUser(const std::shared_ptr<Player> &player) const {
	return m_members.contains(player->getID());
}

bool ChatChannel::admits(const std::shared_ptr<Player> &player) const {
	if (m_ownership) {
		return isInvited(player->getGUID());
	}
	return m_script.canJoin(player, m_name);
}

SpeakClasses ChatChannel::chooseSpeakClass(const Player &player, SpeakClasses type) const {
	switch (getChannelRule(m_key.kind).color) {
		case SpeechColor::AsSent:
			return type;
		case SpeechColor::ByGuildRank: {
			const auto rank = player.getGuildRank();
			return rank && rank->level > 1 ? TALKTYPE_CHANNEL_O : TALKTYPE_CHANNEL_Y;
		}
		case SpeechColor::Yellow:
			break;
	}
	return TALKTYPE_CHANNEL_Y;
}

bool ChatChannel::talk(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &text) const {
	// The script runs first, also for a player that is not a member: some scripts answer to commands.
	const auto speakClass = m_script.onSpeak(player, chooseSpeakClass(*player, type), text);
	const bool isHeard = speakClass && hasUser(player);
	if (isHeard) {
		tellMembers([this, &player, &speakClass, &text](Player &member) { member.sendToChannel(player, *speakClass, text, m_id); });
	}
	return isHeard;
}

void ChatChannel::sendToAll(const std::string &message, SpeakClasses type) const {
	tellMembers([this, &message, type](Player &member) { member.sendChannelMessage("", message, type, m_id); });
}

void ChatChannel::setOwner(const std::shared_ptr<Player> &player) {
	if (!m_ownership) {
		return;
	}

	m_ownership->ownerGuid = player->getGUID();
	m_presence.add(player->getGUID(), m_key, ChannelTie::Owner);
}

bool ChatChannel::isOwner(uint32_t playerGuid) const {
	return m_ownership && m_ownership->ownerGuid == playerGuid;
}

bool ChatChannel::isInvited(uint32_t playerGuid) const {
	return isOwner(playerGuid) || (m_ownership && m_ownership->guests.contains(playerGuid));
}

void ChatChannel::invitePlayer(const std::shared_ptr<Player> &owner, const std::shared_ptr<Player> &target) {
	if (addInvite(target)) {
		target->sendTextMessage(MESSAGE_PARTY_MANAGEMENT, fmt::format("{} invites you to {} private chat channel.", owner->getName(), owner->getPossessivePronoun()));
		confirmGuestChange(*owner, *target, CHANNELEVENT_INVITE);
	}
}

void ChatChannel::excludePlayer(const std::shared_ptr<Player> &owner, const std::shared_ptr<Player> &target) {
	if (removeInvite(target->getGUID())) {
		removeUser(target);
		target->sendClosePrivate(m_id);
		confirmGuestChange(*owner, *target, CHANNELEVENT_EXCLUDE);
	}
}

void ChatChannel::confirmGuestChange(Player &owner, const Player &target, ChannelEvent_t event) const {
	const std::string_view change = event == CHANNELEVENT_INVITE ? "invited" : "excluded";
	owner.sendTextMessage(MESSAGE_PARTY_MANAGEMENT, fmt::format("{} has been {}.", target.getName(), change));
	announce(target, event);
}

bool ChatChannel::addInvite(const std::shared_ptr<Player> &player) {
	const bool isNew = m_ownership && m_ownership->guests.try_emplace(player->getGUID(), player).second;
	if (isNew) {
		m_presence.add(player->getGUID(), m_key, ChannelTie::Invited);
	}
	return isNew;
}

bool ChatChannel::removeInvite(uint32_t playerGuid) {
	const bool wasInvited = m_ownership && m_ownership->guests.erase(playerGuid) != 0;
	if (wasInvited) {
		m_presence.remove(playerGuid, m_key, ChannelTie::Invited);
	}
	return wasInvited;
}

void ChatChannel::setNameAndVisibility(std::string name, bool isPublic) {
	m_name = std::move(name);
	m_isPublic = isPublic;
}

bool ChatChannel::loadScript(LuaScriptInterface &lua, const std::string &file, const std::string &scriptName) {
	return m_script.load(lua, file, scriptName);
}

void ChatChannel::readmitMembers() {
	for (const auto &[memberId, member] : releaseMembers()) {
		// The script can refuse the member, who then stays out without any message.
		static_cast<void>(addUser(member));
	}
}

UsersMap ChatChannel::releaseMembers() {
	auto members = std::exchange(m_members, {});
	for (const auto &[memberId, member] : members) {
		m_presence.remove(member->getGUID(), m_key, ChannelTie::Member);
	}
	return members;
}

UsersMap ChatChannel::releaseEverybody() {
	if (m_ownership) {
		for (const auto &[guestGuid, guest] : m_ownership->guests) {
			m_presence.remove(guestGuid, m_key, ChannelTie::Invited);
		}
		m_presence.remove(m_ownership->ownerGuid, m_key, ChannelTie::Owner);
		m_ownership.emplace();
	}
	return releaseMembers();
}

const InvitedMap* ChatChannel::getInvitedUsers() const {
	return m_ownership ? &m_ownership->guests : nullptr;
}
