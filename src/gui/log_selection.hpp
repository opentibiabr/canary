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
	#include <compare>
	#include <cstdint>
	#include <string_view>
	#include <utility>
#endif

namespace gui {
	struct LogEntry;

	struct LogPosition {
		/** LogEntry::id, which stays valid when older lines are dropped. Zero is no line. */
		uint64_t line = 0;
		/** Bytes before the position. */
		size_t offset = 0;

		auto operator<=>(const LogPosition &) const = default;
	};

	/** What the operator selected in the log: a part of one line, or several whole lines. */
	class LogSelection {
	public:
		void start(const LogPosition &position);
		/** Does nothing without a start, which a drag loses if its lines are dropped meanwhile. */
		void extend(const LogPosition &position);
		/** Selects the text between spaces around the position. */
		void selectWord(const LogPosition &position, std::string_view text);
		void clear();

		/** Whether there is a place to extend from, even with nothing selected yet. */
		[[nodiscard]] bool hasStart() const {
			return anchor.line != 0;
		}
		[[nodiscard]] bool isEmpty() const {
			return anchor == end;
		}
		[[nodiscard]] bool hasWholeLines() const {
			return anchor.line != end.line;
		}
		[[nodiscard]] uint64_t lastLine() const;
		/** Whether the line has something selected. */
		[[nodiscard]] bool contains(const LogEntry &entry) const;
		/** Selected bytes of the text of the line, from the first one to the one after the last. */
		[[nodiscard]] std::pair<size_t, size_t> rangeIn(const LogEntry &entry) const;

	private:
		LogPosition anchor;
		LogPosition end;
	};
}
