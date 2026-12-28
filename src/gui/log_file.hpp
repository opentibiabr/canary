/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "gui/log_buffer.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <filesystem>
	#include <fstream>
	#include <mutex>
#endif

namespace gui {
	/**
	 * Complete log on disk, in UTF-8. It continues the file of the previous run.
	 *
	 * Each entry reaches the file before write returns, so a crash loses nothing.
	 * A file that is already too large when it is opened gets the date in its name
	 * and a new one starts. Nothing is ever deleted.
	 */
	class LogFile {
	public:
		LogFile(std::filesystem::path path, uintmax_t archiveSize);

		/** Thread-safe. Does nothing when the file could not be opened. */
		void write(const LogEntry &entry);

		[[nodiscard]] bool isOpen() const {
			return opened;
		}
		[[nodiscard]] const std::filesystem::path &getPath() const {
			return path;
		}

	private:
		const std::filesystem::path path;
		std::mutex mutex;
		std::ofstream file;
		bool opened = false;
	};
}
