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
	#include <cstdint>
	#include <memory>
	#include <mutex>
	#include <string>
	#include <vector>
#endif

namespace gui {
	enum class ServerStatus : uint8_t {
		Starting,
		Online,
		Closed,
		Maintenance,
		ShuttingDown
	};

	struct PlayerRow {
		std::string name;
		std::string vocation;
		uint32_t level = 0;
		uint16_t x = 0;
		uint16_t y = 0;
		uint8_t z = 0;
	};

	/** Plain copy of what the window shows. It must never hold a pointer to a game object. */
	struct ServerSnapshot {
		ServerStatus status = ServerStatus::Starting;
		std::string serverName;
		uint64_t uptimeSeconds = 0;
		size_t players = 0;
		size_t playersRecord = 0;
		size_t monsters = 0;
		size_t npcs = 0;
		bool reloadAllowed = false;
		std::vector<PlayerRow> playerRows;
	};

	/** Holds the latest snapshot. Readers keep the one they took, even after a newer one is published. */
	class SnapshotBoard {
	public:
		void publish(ServerSnapshot snapshot);
		[[nodiscard]] std::shared_ptr<const ServerSnapshot> latest() const;

	private:
		mutable std::mutex mutex;
		std::shared_ptr<const ServerSnapshot> current = std::make_shared<const ServerSnapshot>();
	};

	[[nodiscard]] std::string formatUptime(uint64_t seconds);
}
