/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/interactions/chat/channel_rules.hpp"
#include "creatures/interactions/chat/channel_script.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <optional>
	#include <string>
#endif

class ChannelPresence;

enum ChannelEvent_t : uint8_t;

using UsersMap = std::map<uint32_t, std::shared_ptr<Player>>;
using InvitedMap = std::map<uint32_t, std::shared_ptr<Player>>;

// One channel of any kind. The rules of its kind say what is different, see channel_rules.hpp.
//
// The members are visited in the order of their creature id. A script can come back to the channel, so no walk over the
// members calls one.
class ChatChannel final {
public:
	// The presence must live longer than the use of the channel. It is told about every change here.
	ChatChannel(const ChannelKey &key, std::string name, ChannelPresence &presence);

	ChatChannel(const ChatChannel &) = delete;
	ChatChannel &operator=(const ChatChannel &) = delete;

	// Makes the player a member and tells the others. False when the player already is one or the script refuses.
	[[nodiscard]] bool addUser(const std::shared_ptr<Player> &player);
	// Takes the member out and tells the others. False when the player is not a member.
	bool removeUser(const std::shared_ptr<Player> &player);
	[[nodiscard]] bool hasUser(const std::shared_ptr<Player> &player) const;
	// The player can see and open the channel now. It can run a script.
	[[nodiscard]] bool admits(const std::shared_ptr<Player> &player) const;

	// False when the script blocks the text or the player is not a member.
	bool talk(const std::shared_ptr<Player> &player, SpeakClasses type, const std::string &text) const;
	// Without author and without any check.
	void sendToAll(const std::string &message, SpeakClasses type) const;

	// These work only in a channel of a kind with owner.
	void setOwner(const std::shared_ptr<Player> &player);
	[[nodiscard]] bool isOwner(uint32_t playerGuid) const;
	// Also true for the owner.
	[[nodiscard]] bool isInvited(uint32_t playerGuid) const;
	void invitePlayer(const std::shared_ptr<Player> &owner, const std::shared_ptr<Player> &target);
	void excludePlayer(const std::shared_ptr<Player> &owner, const std::shared_ptr<Player> &target);
	bool removeInvite(uint32_t playerGuid);

	void setNameAndVisibility(std::string name, bool isPublic);
	[[nodiscard]] bool loadScript(LuaScriptInterface &lua, const std::string &file, const std::string &scriptName);
	// Every member enters again, so the script can refuse the ones it does not want anymore.
	void readmitMembers();
	// Takes out the members, the guests and the owner without telling anybody. Returns the ones that were members.
	UsersMap releaseEverybody();

	[[nodiscard]] const ChannelKey &getKey() const {
		return m_key;
	}
	// The id that the client uses.
	[[nodiscard]] uint16_t getId() const {
		return m_id;
	}
	[[nodiscard]] const std::string &getName() const {
		return m_name;
	}
	// A public channel does not tell who enters and leaves.
	[[nodiscard]] bool isPublicChannel() const {
		return m_isPublic;
	}
	[[nodiscard]] const UsersMap &getUsers() const {
		return m_members;
	}
	// Null when the kind has no owner. The owner is not in the list.
	[[nodiscard]] const InvitedMap* getInvitedUsers() const;

private:
	struct Ownership {
		uint32_t ownerGuid = 0;
		InvitedMap guests;
	};

	// Calls it with each member, in order. It must not run a script.
	void tellMembers(const auto &tell) const;
	// Tells the members what happened to the player. A public channel stays silent.
	void announce(const Player &player, ChannelEvent_t event) const;
	// The owner receives a text and all the members receive the event.
	void confirmGuestChange(Player &owner, const Player &target, ChannelEvent_t event) const;
	// False when the player already is a guest.
	[[nodiscard]] bool addInvite(const std::shared_ptr<Player> &player);

	[[nodiscard]] UsersMap releaseMembers();
	[[nodiscard]] SpeakClasses chooseSpeakClass(const Player &player, SpeakClasses type) const;

	ChannelKey m_key;
	uint16_t m_id = 0;
	bool m_isPublic = false;
	std::string m_name;
	UsersMap m_members;
	std::optional<Ownership> m_ownership;
	ChannelScript m_script;
	ChannelPresence &m_presence;
};
