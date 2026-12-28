/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/log_file.hpp"

#include "gui/local_time.hpp"
#include "gui/text_encoding.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <utility>

	#include <fmt/format.h>
#endif

namespace gui {
	namespace {
		const char* nameOf(LogLevel level) {
			static constexpr std::array<const char*, static_cast<size_t>(LogLevel::Last)> names { "debug", "info", "warning", "error", "critical" };
			return names[static_cast<size_t>(level)];
		}

		void archive(const std::filesystem::path &path) {
			const auto now = toLocalTime(std::chrono::system_clock::now());
			if (!now) {
				return;
			}
			auto target = path;
			target.replace_filename(fmt::format("{}-{:04}-{:02}-{:02}_{:02}-{:02}-{:02}{}", path.stem().string(), now->tm_year + 1900, now->tm_mon + 1, now->tm_mday, now->tm_hour, now->tm_min, now->tm_sec, path.extension().string()));
			// If another program holds the file, it just keeps growing until the next start.
			std::error_code error;
			if (!std::filesystem::exists(target, error)) {
				std::filesystem::rename(path, target, error);
			}
		}
	}

	LogFile::LogFile(std::filesystem::path filePath, uintmax_t archiveSize) :
		path(std::move(filePath)) {
		std::error_code error;
		std::filesystem::create_directories(path.parent_path(), error);
		const auto size = std::filesystem::file_size(path, error);
		if (!error && size >= archiveSize) {
			archive(path);
		}
		file.open(path, std::ios::binary | std::ios::app);
		opened = file.is_open();
	}

	void LogFile::write(const LogEntry &entry) {
		if (!opened) {
			return;
		}

		std::string date = "unknown time";
		if (const auto time = toLocalTime(entry.time)) {
			const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(entry.time.time_since_epoch()).count() % 1000;
			date = fmt::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}", time->tm_year + 1900, time->tm_mon + 1, time->tm_mday, time->tm_hour, time->tm_min, time->tm_sec, milliseconds);
		}
		const auto line = fmt::format("[{}] [{}] {}\n", date, nameOf(entry.level), toUtf8(entry.text));

		std::scoped_lock lock(mutex);
		// A full disk must not silence the log for good once there is space again.
		file.clear();
		file.write(line.data(), static_cast<std::streamsize>(line.size()));
		file.flush();
	}
}
