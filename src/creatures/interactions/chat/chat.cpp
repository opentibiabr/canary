/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/interactions/chat/chat.hpp"

#include "config/configmanager.hpp"
#include "creatures/interactions/chat/chat_channel.hpp"
#include "creatures/players/grouping/guild.hpp"
#include "creatures/players/grouping/party.hpp"
#include "creatures/players/player.hpp"
#include "lib/di/container.hpp"
#include "lua/scripts/luascript.hpp"
#include "utils/pugicast.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <string_view>
	#include <utility>

	#include <pugixml.hpp>
#endif

namespace {
	constexpr uint32_t firstPrivateId = 100;
	constexpr uint32_t lastPrivateId = 9999;

	// The guild or the party of a player. The name is valid while the player stays in it.
	struct PlayerGroup {
		ChannelKey key;
		std::string_view channelName;
	};

	[[nodiscard]] std::optional<PlayerGroup> findGroup(const Player &player, ChannelKind kind) {
		if (kind == ChannelKind::Guild) {
			if (const auto guild = player.getGuild()) {
				return PlayerGroup { .key = { kind, guild->getId() }, .channelName = guild->getName() };
			}
		}
		if (kind == ChannelKind::Party) {
			if (const auto party = player.getParty()) {
				return PlayerGroup { .key = { kind, party->getNumber() }, .channelName = "Party" };
			}
		}
		return std::nullopt;
	}

	[[nodiscard]] std::string getChannelsDirectory() {
		return g_configManager().getString(CORE_DIRECTORY) + "/chatchannels/";
	}
}

Chat::Chat() :
	m_privateChannelOffer(std::make_shared<ChatChannel>(ChannelKey { ChannelKind::Private, CHANNEL_PRIVATE }, "Private Chat Channel", m_presence)) { }

Chat::~Chat() = default;

Chat &Chat::getInstance() {
	return inject<Chat>();
}

bool Chat::load() {
	const auto file = getChannelsDirectory() + "chatchannels.xml";
	pugi::xml_document document;
	if (const auto result = document.load_file(file.c_str()); !result) {
		printXMLError(__FUNCTION__, file, result);
		return false;
	}

	for (const auto &node : document.child("channels").children()) {
		const ChannelKey key { ChannelKind::Configured, pugi::cast<uint16_t>(node.attribute("id").value()) };
		auto channel = find(key);
		const bool existed = channel != nullptr;
		if (!existed) {
			channel = add(key, {});
		}
		channel->setNameAndVisibility(node.attribute("name").as_string(), node.attribute("public").as_bool());

		if (const auto script = node.attribute("script"); script && !loadScript(*channel, script.as_string())) {
			g_logger().warn("[Chat::load]{} Can not load script: {}", existed ? " -" : "", script.as_string());
		}

		if (existed) {
			channel->readmitMembers();
		}
	}
	return true;
}

bool Chat::loadScript(ChatChannel &channel, const std::string &scriptName) {
	if (!m_lua) {
		m_lua = std::make_unique<LuaScriptInterface>("Chat Interface");
		m_lua->initState();
	}
	return channel.loadScript(*m_lua, getChannelsDirectory() + "scripts/" + scriptName, scriptName);
}

std::shared_ptr<ChatChannel> Chat::find(const ChannelKey &key) const {
	const auto channel = m_channels.find(key);
	return channel != m_channels.end() ? channel->second : nullptr;
}

std::shared_ptr<ChatChannel> Chat::findNextConfigured(uint16_t channelId) const {
	const auto next = m_channels.upper_bound({ ChannelKind::Configured, channelId });
	return next != m_channels.end() && next->first.kind == ChannelKind::Configured ? next->second : nullptr;
}

std::shared_ptr<ChatChannel> Chat::add(const ChannelKey &key, std::string name) {
	auto channel = std::make_shared<ChatChannel>(key, std::move(name), m_presence);
	m_channels.insert_or_assign(key, channel);
	return channel;
}

std::shared_ptr<ChatChannel> Chat::getChannel(const std::shared_ptr<Player> &player, uint16_t channelId) const {
	if (const auto kind = getKindOfSharedId(channelId)) {
		const auto group = findGroup(*player, *kind);
		return group ? find(group->key) : nullptr;
	}

	// An id of the XML file hides the private channel with the same id, also when the script refuses the player.
	auto channel = find({ ChannelKind::Configured, channelId });
	if (!channel) {
		channel = find({ ChannelKind::Private, channelId });
	}
	if (channel && !channel->admits(player)) {
		channel.reset();
	}
	return channel;
}

std::shared_ptr<ChatChannel> Chat::getChannelById(uint16_t channelId) const {
	return find({ ChannelKind::Configured, channelId });
}

std::shared_ptr<ChatChannel> Chat::getGuildChannelById(uint32_t guildId) const {
	return find({ ChannelKind::Guild, guildId });
}

std::shared_ptr<ChatChannel> Chat::getPrivateChannel(const std::shared_ptr<Player> &player) const {
	const auto key = m_presence.getOwned(player->getGUID());
	return key ? find(*key) : nullptr;
}

ChannelList Chat::getChannelList(const std::shared_ptr<Player> &player) {
	ChannelList list;
	for (const auto kind : { ChannelKind::Guild, ChannelKind::Party }) {
		if (auto channel = obtainGroupChannel(*player, kind)) {
			list.push_back(std::move(channel));
		}
	}

	// The id 0 always means the guild, so a channel of the XML file with it is never asked.
	for (auto next = findNextConfigured(0); next; next = findNextConfigured(next->getId())) {
		if (auto channel = getChannel(player, next->getId())) {
			list.push_back(std::move(channel));
		}
	}

	const auto playerGuid = player->getGUID();
	for (auto key = m_presence.getNext(playerGuid, { ChannelKind::Private, 0 }); key; key = m_presence.getNext(playerGuid, *key)) {
		if (auto channel = find(*key); channel && channel->isInvited(playerGuid)) {
			list.push_back(std::move(channel));
		}
	}

	if (canCreatePrivateChannel(*player)) {
		list.push_back(m_privateChannelOffer);
	}
	return list;
}

std::shared_ptr<ChatChannel> Chat::obtainGroupChannel(const Player &player, ChannelKind kind) {
	const auto group = findGroup(player, kind);
	if (!group) {
		return nullptr;
	}

	if (auto channel = find(group->key)) {
		return channel;
	}
	return add(group->key, std::string(group->channelName));
}

std::shared_ptr<ChatChannel> Chat::createPrivateChannel(const std::shared_ptr<Player> &player) {
	// The file can have a channel with the id of the offer, and who can use that one cannot create another.
	const bool isOffered = !getChannel(player, CHANNEL_PRIVATE) && canCreatePrivateChannel(*player);
	const auto channelId = isOffered ? findFreePrivateId() : std::nullopt;
	if (!channelId) {
		return nullptr;
	}

	auto channel = add({ ChannelKind::Private, *channelId }, player->getName() + "'s Channel");
	channel->setOwner(player);
	return channel->addUser(player) ? channel : nullptr;
}

bool Chat::canCreatePrivateChannel(const Player &player) const {
	return player.isPremium() && !m_presence.getOwned(player.getGUID());
}

std::optional<uint32_t> Chat::findFreePrivateId() const {
	uint32_t candidate = firstPrivateId;
	for (auto used = m_channels.lower_bound({ ChannelKind::Private, firstPrivateId }); used != m_channels.end(); ++used) {
		if (used->first != ChannelKey { ChannelKind::Private, candidate }) {
			break;
		}
		++candidate;
	}
	return candidate <= lastPrivateId ? std::optional(candidate) : std::nullopt;
}

void Chat::deletePartyChannel(uint32_t partyNumber) {
	if (const auto channel = m_channels.extract({ ChannelKind::Party, partyNumber })) {
		channel.mapped()->releaseEverybody();
	}
}

void Chat::closeIfOwner(ChatChannel &channel, uint32_t playerGuid) {
	if (!channel.isOwner(playerGuid)) {
		return;
	}

	m_channels.erase(channel.getKey());
	for (const auto &[memberId, member] : channel.releaseEverybody()) {
		member->sendClosePrivate(channel.getId());
	}
}

std::shared_ptr<ChatChannel> Chat::addUserToChannel(const std::shared_ptr<Player> &player, uint16_t channelId) {
	const auto kind = getKindOfSharedId(channelId);
	auto channel = kind ? obtainGroupChannel(*player, *kind) : getChannel(player, channelId);
	if (channel && !channel->addUser(player)) {
		channel.reset();
	}
	return channel;
}

bool Chat::removeUserFromChannel(const std::shared_ptr<Player> &player, uint16_t channelId) {
	// The script can refuse a player who entered before, and this player must still be able to leave.
	auto channel = getChannel(player, channelId);
	if (!channel) {
		channel = getChannelById(channelId);
	}

	const bool hasLeft = channel && channel->removeUser(player);
	if (hasLeft) {
		closeIfOwner(*channel, player->getGUID());
	}
	return hasLeft;
}

void Chat::removeUserFromAllChannels(const std::shared_ptr<Player> &player) {
	// The walk starts after this key, and nobody can enter a channel of the XML file with the id 0.
	constexpr ChannelKey beforeAll {};
	static_assert(static_cast<uint8_t>(ChannelKind::Configured) == 0, "the walk does not see a kind before this one");

	const auto playerGuid = player->getGUID();
	for (auto key = m_presence.getNext(playerGuid, beforeAll); key; key = m_presence.getNext(playerGuid, *key)) {
		const auto channel = find(*key);
		if (!channel) {
			continue;
		}

		channel->removeInvite(playerGuid);
		channel->removeUser(player);
		closeIfOwner(*channel, playerGuid);
	}
	m_presence.release(playerGuid);
}

bool Chat::talkToChannel(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &text, uint16_t channelId) const {
	const auto channel = getChannel(player, channelId);
	return channel && channel->talk(player, type, text);
}
