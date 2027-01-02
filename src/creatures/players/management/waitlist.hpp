/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstddef>
	#include <cstdint>
	#include <memory>
	#include <vector>
#endif

class Player;

/**
 * The players that wait for a place in a full server. Premium players stay before all the others.
 */
class LoginQueue {
public:
	/**
	 * Adds the player at the end of the queue, or renews the entry of a player that already waits.
	 * A player whose premium status changed goes to the end of the other group.
	 * @return the place of the player, which starts at 1.
	 */
	std::size_t join(uint32_t playerGUID, bool isPremium, int64_t now);
	void leave(uint32_t playerGUID);
	void removeExpired(int64_t now);

	/**
	 * @return the place of the player, which starts at 1, or 0 if the player does not wait.
	 */
	[[nodiscard]] std::size_t getPlace(uint32_t playerGUID) const;
	[[nodiscard]] bool empty() const {
		return m_premium.empty() && m_regular.empty();
	}

private:
	struct Entry {
		uint32_t playerGUID;
		int64_t expiresAt;
	};

	std::vector<Entry> m_premium;
	std::vector<Entry> m_regular;
};

class WaitingList {
public:
	static WaitingList &getInstance();

	bool clientLogin(const std::shared_ptr<Player> &player);
	std::size_t getClientSlot(const std::shared_ptr<Player> &player) const;
	static std::size_t getTime(std::size_t slot);

private:
	LoginQueue m_queue;
};
