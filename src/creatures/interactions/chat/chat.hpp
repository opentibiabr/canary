/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/interactions/chat/channel_presence.hpp"
#include "creatures/interactions/chat/channel_rules.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <optional>
	#include <string>
	#include <vector>
#endif

class ChatChannel;
class LuaScriptInterface;
class Player;

enum SpeakClasses : uint8_t;

using ChannelList = std::vector<std::shared_ptr<ChatChannel>>;

// Owns all the channels and decides which one an id means for a player. The guild channel is always 0 and the party channel
// is always 1, so the same id gives a different channel to each player.
//
// The script of a channel can open and close channels or load the file again. For this reason, nothing here keeps an iterator
// while a script can run.
class Chat {
public:
	Chat();
	~Chat();

	Chat(const Chat &) = delete;
	Chat &operator=(const Chat &) = delete;

	static Chat &getInstance();

	// Reads the XML file. The channels that already exist change, and none is removed. False when the file cannot be read, and
	// then nothing changes.
	bool load();

	// The channel that the id means for the player now, if the player can use it. It can run the script of the channel, and
	// it does not say if the player is a member.
	[[nodiscard]] std::shared_ptr<ChatChannel> getChannel(const std::shared_ptr<Player> &player, uint16_t channelId) const;
	// Only the ones of the XML file.
	[[nodiscard]] std::shared_ptr<ChatChannel> getChannelById(uint16_t channelId) const;
	[[nodiscard]] std::shared_ptr<ChatChannel> getGuildChannelById(uint32_t guildId) const;
	// The one that the player owns.
	[[nodiscard]] std::shared_ptr<ChatChannel> getPrivateChannel(const std::shared_ptr<Player> &player) const;
	// What the client shows to choose from, in this order. It creates the channels of the guild and of the party.
	[[nodiscard]] ChannelList getChannelList(const std::shared_ptr<Player> &player);

	// The player becomes the owner and enters. Null when the player cannot have one now.
	std::shared_ptr<ChatChannel> createPrivateChannel(const std::shared_ptr<Player> &player);
	// Ends the channel of a party without telling its members.
	void deletePartyChannel(uint32_t partyNumber);

	// Null when the player did not enter.
	std::shared_ptr<ChatChannel> addUserToChannel(const std::shared_ptr<Player> &player, uint16_t channelId);
	// A private channel ends when its owner leaves.
	bool removeUserFromChannel(const std::shared_ptr<Player> &player, uint16_t channelId);
	// Also forgets the invitations.
	void removeUserFromAllChannels(const std::shared_ptr<Player> &player);

	bool talkToChannel(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &text, uint16_t channelId) const;

private:
	[[nodiscard]] std::shared_ptr<ChatChannel> find(const ChannelKey &key) const;
	// The first one of the XML file with an id above this.
	[[nodiscard]] std::shared_ptr<ChatChannel> findNextConfigured(uint16_t channelId) const;
	std::shared_ptr<ChatChannel> add(const ChannelKey &key, std::string name);

	// The channel of the guild or party of the player, created when it does not exist. Null without a guild or party.
	[[nodiscard]] std::shared_ptr<ChatChannel> obtainGroupChannel(const Player &player, ChannelKind kind);
	// Only a premium player, and only one channel for each.
	[[nodiscard]] bool canCreatePrivateChannel(const Player &player) const;
	[[nodiscard]] std::optional<uint32_t> findFreePrivateId() const;
	// A private channel ends with its owner, and its members are told. The caller keeps the channel alive.
	void closeIfOwner(ChatChannel &channel, uint32_t playerGuid);

	[[nodiscard]] bool loadScript(ChatChannel &channel, const std::string &scriptName);

	ChannelPresence m_presence;
	std::map<ChannelKey, std::shared_ptr<ChatChannel>> m_channels;
	// The line of the list that lets the player create a private channel. It is not a real channel.
	std::shared_ptr<ChatChannel> m_privateChannelOffer;
	// Created with the first script.
	std::unique_ptr<LuaScriptInterface> m_lua;
};

constexpr auto g_chat = Chat::getInstance;
