/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/log_selection.hpp"

#include "gui/log_buffer.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

namespace gui {
	void LogSelection::start(const LogPosition &position) {
		anchor = position;
		end = position;
	}

	void LogSelection::extend(const LogPosition &position) {
		if (hasStart()) {
			end = position;
		}
	}

	void LogSelection::selectWord(const LogPosition &position, std::string_view text) {
		const auto offset = std::min(position.offset, text.size());
		const auto space = text.substr(0, offset).rfind(' ');
		anchor = { position.line, space == std::string_view::npos ? 0 : space + 1 };
		end = { position.line, std::min(text.find(' ', offset), text.size()) };
	}

	void LogSelection::clear() {
		*this = {};
	}

	uint64_t LogSelection::lastLine() const {
		return std::max(anchor.line, end.line);
	}

	bool LogSelection::contains(const LogEntry &entry) const {
		return !isEmpty() && entry.id >= std::min(anchor.line, end.line) && entry.id <= lastLine();
	}

	std::pair<size_t, size_t> LogSelection::rangeIn(const LogEntry &entry) const {
		if (!contains(entry)) {
			return {};
		}
		if (hasWholeLines()) {
			return { 0, entry.text.size() };
		}
		const auto [first, last] = std::minmax(anchor.offset, end.offset);
		return { std::min(first, entry.text.size()), std::min(last, entry.text.size()) };
	}
}
