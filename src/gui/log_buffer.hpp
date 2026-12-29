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
	#include <array>
	#include <atomic>
	#include <chrono>
	#include <cstdint>
	#include <deque>
	#include <mutex>
	#include <string>
	#include <string_view>
	#include <vector>
#endif

namespace gui {
	enum class LogLevel : uint8_t {
		Debug,
		Info,
		Warning,
		Error,
		Critical,
		Last
	};

	struct LogEntry {
		std::chrono::system_clock::time_point time;
		LogLevel level = LogLevel::Info;
		std::string text;
		/** Given by LogHistory, from 1, in the order of the lines and never used again. */
		uint64_t id = 0;
	};

	/**
	 * Hands log entries over from the threads that log to the window thread.
	 *
	 * The lock only covers moving one entry in or swapping the whole queue out, so
	 * a slow or minimized window never holds a game thread back. When nobody
	 * drains it, the oldest entries are dropped and counted.
	 */
	class LogBuffer {
	public:
		struct Batch {
			std::deque<LogEntry> entries;
			size_t dropped = 0;
		};

		explicit LogBuffer(size_t capacity);

		void push(LogEntry entry);
		[[nodiscard]] Batch drain();

		/** Discards what is queued and turns every later push into a no-op. */
		void close();

	private:
		const size_t capacity;
		std::atomic_bool closed = false;
		std::mutex mutex;
		std::deque<LogEntry> entries;
		size_t dropped = 0;
	};

	/** Splits text that arrives in pieces of any size into lines. */
	class LineAssembler {
	public:
		/** Returns the lines that the piece completes. The rest waits for the next piece. */
		[[nodiscard]] std::vector<std::string> append(std::string_view piece);
		/** Returns the text that never got its line break, empty if there is none. */
		[[nodiscard]] std::string finish();

	private:
		std::string pending;
	};

	struct LogFilter {
		std::array<bool, static_cast<size_t>(LogLevel::Last)> levels { true, true, true, true, true };
		std::string search;

		[[nodiscard]] bool matches(const LogEntry &entry) const;
		bool operator==(const LogFilter &) const = default;
	};

	/** Bounded, filterable log kept by the window. Not thread-safe: window thread only. */
	class LogHistory {
	public:
		explicit LogHistory(size_t capacity);

		/** Adds the batch, one entry per text line, and drops the oldest lines beyond the capacity. Returns how many of the visible ones it dropped. */
		size_t append(LogBuffer::Batch batch);
		void setFilter(const LogFilter &newFilter);
		void clear();

		[[nodiscard]] const LogFilter &getFilter() const {
			return filter;
		}
		[[nodiscard]] size_t size() const {
			return entries.size();
		}
		/** Entries that pass the filter. Invalidated by append, setFilter and clear. */
		[[nodiscard]] const std::vector<const LogEntry*> &visible() const {
			return visibleEntries;
		}

	private:
		void refreshVisible();

		const size_t capacity;
		LogFilter filter;
		uint64_t nextId = 1;
		std::deque<LogEntry> entries;
		std::vector<const LogEntry*> visibleEntries;
	};
}
