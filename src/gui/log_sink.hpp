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
	#include <memory>
#endif

namespace gui {
	class LogBuffer;

	/** Buffer that the log sink fills. It lives as long as either the sink or the window uses it. */
	[[nodiscard]] const std::shared_ptr<LogBuffer> &getLogBuffer();

	/**
	 * Adds the window sink to the default spdlog logger.
	 *
	 * spdlog does not synchronize its list of sinks, so this must run while the
	 * logger is being created, before a second thread exists. For the same reason
	 * the sink is never taken out of the list: closing the buffer disables it.
	 */
	void installLogSink();

	/** From now on the sink also writes to the standard output, for a console opened after the logger. */
	void printLogToStandardOutput();
}
