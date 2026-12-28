/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/console_takeover.hpp"

#include "gui/log_buffer.hpp"
#include "gui/log_sink.hpp"

#include <Windows.h>
#include <csignal>
#include <fcntl.h>
#include <io.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstdio>
	#include <string_view>
	#include <utility>
#endif

namespace gui {
	namespace {
		constexpr int StandardInput = 0;
		constexpr int StandardOutput = 1;
		constexpr int StandardError = 2;

		bool isConsole(int descriptor) {
			DWORD mode = 0;
			return GetConsoleMode(reinterpret_cast<HANDLE>(_get_osfhandle(descriptor)), &mode) != 0;
		}

		bool ownsConsole() {
			// The list has every process attached to the console, and a shell would be one of them.
			std::array<DWORD, 2> processes {};
			return GetConsoleProcessList(processes.data(), static_cast<DWORD>(processes.size())) == 1 && isConsole(StandardOutput) && isConsole(StandardError);
		}

		void redirect(int descriptor, const char* path, int flags) {
			int file = -1;
			if (_sopen_s(&file, path, flags | _O_NOINHERIT, _SH_DENYNO, 0) == 0) {
				(void)_dup2(file, descriptor);
				_close(file);
			}
		}

		void setOutputBuffering() {
			// A pipe is buffered by default, which would show the text late or never.
			(void)setvbuf(stdout, nullptr, _IONBF, 0);
			(void)setvbuf(stderr, nullptr, _IONBF, 0);
		}

		/** Hands the event to the handlers of the server, which save before the process ends. */
		BOOL WINAPI raiseConsoleSignal(DWORD event) {
			std::raise(event == CTRL_C_EVENT ? SIGINT : SIGBREAK);
			return TRUE;
		}

		void readOutput(int descriptor, const std::shared_ptr<LogBuffer> &logs) {
			LineAssembler assembler;
			std::array<char, 4096> chunk {};
			int size = 0;
			while ((size = _read(descriptor, chunk.data(), static_cast<unsigned int>(chunk.size()))) > 0) {
				for (auto &line : assembler.append({ chunk.data(), static_cast<size_t>(size) })) {
					logs->push({ std::chrono::system_clock::now(), LogLevel::Info, std::move(line) });
				}
			}
			_close(descriptor);
		}
	}

	ConsoleTakeover::ConsoleTakeover(std::shared_ptr<LogBuffer> logs) :
		logs(std::move(logs)) { }

	ConsoleTakeover::~ConsoleTakeover() {
		if (taken) {
			// Closes the last writers of the pipe, which ends the reader.
			redirect(StandardOutput, "NUL", _O_WRONLY);
			redirect(StandardError, "NUL", _O_WRONLY);
		}
	}

	void ConsoleTakeover::take() {
		if (taken || !ownsConsole()) {
			return;
		}

		std::array<int, 2> pipe {};
		if (_pipe(pipe.data(), 64 * 1024, _O_BINARY | _O_NOINHERIT) != 0) {
			return;
		}
		// The reader comes first: a full pipe would block whoever prints.
		reader = std::jthread([descriptor = pipe[0], logs = logs] { readOutput(descriptor, logs); });
		(void)_dup2(pipe[1], StandardOutput);
		(void)_dup2(pipe[1], StandardError);
		_close(pipe[1]);
		setOutputBuffering();

		redirect(StandardInput, "NUL", _O_RDONLY);
		FreeConsole();
		taken = true;
	}

	void ConsoleTakeover::giveBack() {
		if (!std::exchange(taken, false)) {
			return;
		}

		const bool hasConsole = AllocConsole() != 0;
		redirect(StandardOutput, hasConsole ? "CONOUT$" : "NUL", _O_WRONLY);
		redirect(StandardError, hasConsole ? "CONOUT$" : "NUL", _O_WRONLY);
		if (hasConsole) {
			redirect(StandardInput, "CONIN$", _O_RDONLY);
			// A new console drops the handler that the runtime installed for the first one,
			// and without it Ctrl+C or the X would end the process before it saves.
			SetConsoleCtrlHandler(raiseConsoleSignal, TRUE);
			// The console sink of spdlog still holds the handle of the first console.
			printLogToStandardOutput();
		}
	}
}
