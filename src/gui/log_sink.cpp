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

#include <spdlog/sinks/sink.h>
#include <spdlog/spdlog.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <atomic>
	#include <cstdio>
	#include <string>
	#include <string_view>
	#include <utility>
#endif

namespace gui {
	namespace {
		constexpr size_t LogBufferCapacity = 5000;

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
		 * Copies the message into the buffer, which has its own lock. It must never log.
		 * It only prints after the window is lost together with the console it replaced.
		 */
		class LogBufferSink final : public spdlog::sinks::sink {
		public:
			explicit LogBufferSink(std::shared_ptr<LogBuffer> buffer) :
				buffer(std::move(buffer)) { }

			void log(const spdlog::details::log_msg &message) override {
				buffer->push({ std::chrono::time_point_cast<std::chrono::system_clock::duration>(message.time), toLogLevel(message.level), std::string(message.payload.data(), message.payload.size()) });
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
		};
	}

	const std::shared_ptr<LogBuffer> &getLogBuffer() {
		static const auto buffer = std::make_shared<LogBuffer>(LogBufferCapacity);
		return buffer;
	}

	void installLogSink() {
		spdlog::default_logger()->sinks().emplace_back(std::make_shared<LogBufferSink>(getLogBuffer()));
	}

	void printLogToStandardOutput() {
		printToStandardOutput.store(true, std::memory_order_relaxed);
	}
}
