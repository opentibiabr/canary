/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/log_sink.hpp"

#include "gui/log_buffer.hpp"
#include "gui/log_file.hpp"
#include "lib/logging/log_with_spd_log.hpp"

#include <spdlog/sinks/sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <atomic>
	#include <cstdio>
	#include <string>
	#include <string_view>
	#include <utility>

	#include <fmt/format.h>
#endif

namespace gui {
	namespace {
		constexpr size_t LogBufferCapacity = 5000;
		constexpr auto LogFilePath = "logs/canary.log";
		constexpr uintmax_t LogFileArchiveSize = 50 * 1024 * 1024;

		std::atomic_bool printToStandardOutput = false;

		LogLevel toLogLevel(spdlog::level::level_enum level) {
			switch (level) {
				case spdlog::level::trace:
				case spdlog::level::debug:
					return LogLevel::Debug;
				case spdlog::level::warn:
					return LogLevel::Warning;
				case spdlog::level::err:
					return LogLevel::Error;
				case spdlog::level::critical:
					return LogLevel::Critical;
				default:
					return LogLevel::Info;
			}
		}

		/**
		 * Copies the message into the buffer and into the file, which have their own locks.
		 * It must never log.
		 * It only prints after the window is lost together with the console it replaced.
		 */
		class LogBufferSink final : public spdlog::sinks::sink {
		public:
			LogBufferSink(std::shared_ptr<LogBuffer> buffer, std::shared_ptr<LogFile> file) :
				buffer(std::move(buffer)), file(std::move(file)) { }

			void log(const spdlog::details::log_msg &message) override {
				LogEntry entry { std::chrono::time_point_cast<std::chrono::system_clock::duration>(message.time), toLogLevel(message.level), std::string(message.payload.data(), message.payload.size()) };
				file->write(entry);
				buffer->push(std::move(entry));
				if (printToStandardOutput.load(std::memory_order_relaxed)) {
					const auto level = spdlog::level::to_string_view(message.level);
					const auto line = fmt::format("[{}] {}\n", std::string_view(level.data(), level.size()), std::string_view(message.payload.data(), message.payload.size()));
					(void)fwrite(line.data(), 1, line.size(), stdout);
				}
			}
			void flush() override { }
			void set_pattern(const std::string &) override { }
			void set_formatter(std::unique_ptr<spdlog::formatter>) override { }

		private:
			std::shared_ptr<LogBuffer> buffer;
			std::shared_ptr<LogFile> file;
		};

		/** Shared with the sink, so it does not depend on the order in which statics are destroyed. */
		const std::shared_ptr<LogFile> &getLogFile() {
			static const auto file = [] {
				std::error_code error;
				// Absolute, in case something changes the working directory later.
				return std::make_shared<LogFile>(std::filesystem::absolute(LogFilePath, error), LogFileArchiveSize);
			}();
			return file;
		}
	}

	const std::shared_ptr<LogBuffer> &getLogBuffer() {
		static const auto buffer = std::make_shared<LogBuffer>(LogBufferCapacity);
		return buffer;
	}

	void installLogSink() {
		const auto &file = getLogFile();
		if (!file->isOpen()) {
			auto warning = fmt::format("The log is not being saved: {} cannot be written", LogFilePath);
			// The sink of the window is not installed yet, so this one only reaches the console.
			spdlog::default_logger()->warn(warning);
			getLogBuffer()->push({ std::chrono::system_clock::now(), LogLevel::Warning, std::move(warning) });
		}
		spdlog::default_logger()->sinks().emplace_back(std::make_shared<LogBufferSink>(getLogBuffer(), file));
	}

	void reconnectConsoleSink() {
		// spdlog creates the default logger with a console sink, which keeps the handle of that moment.
		spdlog::default_logger()->sinks().front() = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
		LogWithSpdLog::applyPattern();
	}

	void logPrintedLine(std::string line) {
		LogEntry entry { std::chrono::system_clock::now(), LogLevel::Info, std::move(line) };
		getLogFile()->write(entry);
		getLogBuffer()->push(std::move(entry));
	}

	std::filesystem::path getLogFilePath() {
		const auto &file = getLogFile();
		return file->isOpen() ? file->getPath() : std::filesystem::path();
	}

	void printLogToStandardOutput() {
		printToStandardOutput.store(true, std::memory_order_relaxed);
	}
}
