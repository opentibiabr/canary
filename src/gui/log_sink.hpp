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
	#include <filesystem>
	#include <memory>
	#include <string>
#endif

namespace gui {
	class LogBuffer;

	/** Buffer that the log sink fills. It lives as long as either the sink or the window uses it. */
	[[nodiscard]] const std::shared_ptr<LogBuffer> &getLogBuffer();

	/**
	 * Adds the sink of the window and of the log file to the default spdlog logger.
	 *
	 * spdlog does not synchronize its list of sinks, so this must run while the
	 * logger is being created, before a second thread exists. For the same reason
	 * the sink is never taken out of the list: closing the buffer stops the copy for
	 * the window, and the file still gets what the server logs while it ends.
	 */
	void installLogSink();

	/** Connects the logger to a console opened after it. Only before a second thread exists, as above. */
	void reconnectConsoleSink();

	/** Adds text that did not go through the logger, such as Lua print, to the window and to the file. */
	void logPrintedLine(std::string line);

	/** Absolute path of the complete log, or empty when it cannot be written. */
	[[nodiscard]] std::filesystem::path getLogFilePath();

	/** From now on the sink also writes to the standard output, for a console opened while other threads log. */
	void printLogToStandardOutput();
}
