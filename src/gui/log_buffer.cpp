/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/log_buffer.hpp"

#include "gui/text_encoding.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <utility>

	#include <fmt/format.h>
#endif

namespace gui {
	namespace {
		constexpr char toLowerAscii(char character) {
			return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
		}

		bool containsIgnoreCase(const std::string &text, const std::string &search) {
			return !std::ranges::search(text, search, {}, toLowerAscii, toLowerAscii).empty();
		}
	}

	LogBuffer::LogBuffer(size_t capacity) :
		capacity(std::max<size_t>(capacity, 1)) { }

	void LogBuffer::push(LogEntry entry) {
		if (closed.load(std::memory_order_acquire)) {
			return;
		}

		// Declared before the lock so that the discarded text is freed after it.
		LogEntry discarded;
		std::scoped_lock lock(mutex);
		if (closed.load(std::memory_order_relaxed)) {
			return;
		}
		if (entries.size() >= capacity) {
			discarded = std::move(entries.front());
			entries.pop_front();
			++dropped;
		}
		entries.emplace_back(std::move(entry));
	}

	LogBuffer::Batch LogBuffer::drain() {
		Batch batch;
		std::scoped_lock lock(mutex);
		batch.entries.swap(entries);
		batch.dropped = std::exchange(dropped, 0);
		return batch;
	}

	void LogBuffer::close() {
		std::deque<LogEntry> discarded;
		std::scoped_lock lock(mutex);
		closed.store(true, std::memory_order_release);
		discarded.swap(entries);
	}

	std::vector<std::string> LineAssembler::append(std::string_view piece) {
		std::vector<std::string> lines;
		// What was already waiting has no line break, so only the new piece is searched.
		size_t searchFrom = pending.size();
		pending += piece;
		size_t begin = 0;
		for (size_t end = 0; (end = pending.find('\n', searchFrom)) != std::string::npos; begin = searchFrom = end + 1) {
			const bool hasCarriageReturn = end > begin && pending[end - 1] == '\r';
			lines.emplace_back(pending, begin, end - begin - (hasCarriageReturn ? 1 : 0));
		}
		pending.erase(0, begin);
		return lines;
	}

	std::string LineAssembler::finish() {
		return std::exchange(pending, {});
	}

	bool LogFilter::matches(const LogEntry &entry) const {
		const auto level = static_cast<size_t>(entry.level);
		if (level >= levels.size() || !levels[level]) {
			return false;
		}
		return search.empty() || containsIgnoreCase(entry.text, search);
	}

	LogHistory::LogHistory(size_t capacity) :
		capacity(std::max<size_t>(capacity, 1)) { }

	size_t LogHistory::append(LogBuffer::Batch batch) {
		if (batch.entries.empty()) {
			return 0;
		}

		if (batch.dropped > 0) {
			entries.emplace_back(batch.entries.front().time, LogLevel::Warning, fmt::format("({} older log entries were not shown)", batch.dropped), nextId++);
		}

		for (auto &entry : batch.entries) {
			const auto text = toUtf8(entry.text);
			size_t begin = 0;
			while (begin <= text.size()) {
				const auto end = std::min(text.find('\n', begin), text.size());
				auto line = text.substr(begin, end - begin);
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				// A trailing line break does not start another line.
				if (begin == 0 || end < text.size() || !line.empty()) {
					entries.emplace_back(entry.time, entry.level, std::move(line), nextId++);
				}
				begin = end + 1;
			}
		}

		size_t droppedVisible = 0;
		if (entries.size() > capacity) {
			const auto firstKept = entries.end() - static_cast<std::ptrdiff_t>(capacity);
			const auto firstVisible = std::ranges::lower_bound(visibleEntries, firstKept->id, {}, &LogEntry::id);
			droppedVisible = static_cast<size_t>(firstVisible - visibleEntries.begin());
			entries.erase(entries.begin(), firstKept);
		}
		refreshVisible();
		return droppedVisible;
	}

	void LogHistory::setFilter(const LogFilter &newFilter) {
		if (filter == newFilter) {
			return;
		}
		filter = newFilter;
		refreshVisible();
	}

	void LogHistory::clear() {
		visibleEntries.clear();
		entries.clear();
	}

	void LogHistory::refreshVisible() {
		visibleEntries.clear();
		for (const auto &entry : entries) {
			if (filter.matches(entry)) {
				visibleEntries.emplace_back(&entry);
			}
		}
	}
}
