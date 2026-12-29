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

		/** Written in main, before there are other threads. */
		bool startedWithoutConsole = false;

		bool isConsole(int descriptor) {
			DWORD mode = 0;
			return GetConsoleMode(reinterpret_cast<HANDLE>(_get_osfhandle(descriptor)), &mode) != 0;
		}

		bool ownsConsole() {
			// The list has every process attached to the console, and a shell would be one of them.
			std::array<DWORD, 2> processes {};
			return GetConsoleProcessList(processes.data(), static_cast<DWORD>(processes.size())) == 1 && isConsole(StandardOutput) && isConsole(StandardError);
		}

		bool redirect(int descriptor, const char* path, int flags) {
			int file = -1;
			if (_sopen_s(&file, path, flags | _O_NOINHERIT, _SH_DENYNO, 0) != 0) {
				return false;
			}
			const bool redirected = _dup2(file, descriptor) == 0;
			_close(file);
			return redirected;
		}

		/** Gives the three streams their usual descriptors, which a process without a console does not have. */
		void openStreams(const char* input, const char* output) {
			for (const int descriptor : { StandardInput, StandardOutput, StandardError }) {
				_close(descriptor);
			}
			// In this order: each one takes the lowest free descriptor.
			FILE* stream = nullptr;
			(void)freopen_s(&stream, input, "r", stdin);
			(void)freopen_s(&stream, output, "w", stdout);
			(void)freopen_s(&stream, output, "w", stderr);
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

		void readOutput(int descriptor) {
			LineAssembler assembler;
			std::array<char, 4096> chunk {};
			int size = 0;
			while ((size = _read(descriptor, chunk.data(), static_cast<unsigned int>(chunk.size()))) > 0) {
				for (auto &line : assembler.append({ chunk.data(), static_cast<size_t>(size) })) {
					logPrintedLine(std::move(line));
				}
			}
			if (auto rest = assembler.finish(); !rest.empty()) {
				logPrintedLine(std::move(rest));
			}
			_close(descriptor);
		}
	}

	void prepareConsole(bool needsConsole) {
		std::array<DWORD, 1> processes {};
		const bool hasConsole = GetConsoleProcessList(processes.data(), static_cast<DWORD>(processes.size())) != 0;
		// Negative: the runtime found nothing to connect the stream to.
		if (hasConsole || _fileno(stdout) >= 0 || _fileno(stderr) >= 0) {
			return;
		}
		if (needsConsole && AllocConsole()) {
			openStreams("CONIN$", "CONOUT$");
			setOutputBuffering();
			// Objects created before main already use the logger.
			reconnectConsoleSink();
			return;
		}
		openStreams("NUL", "NUL");
		startedWithoutConsole = true;
	}

	ConsoleTakeover::~ConsoleTakeover() {
		if (taken) {
			// Closes the last writers of the pipe, which ends the reader.
			(void)_dup2(discard, StandardOutput);
			(void)_dup2(discard, StandardError);
		}
		if (discard != -1) {
			_close(discard);
		}
	}

	void ConsoleTakeover::take() {
		if (taken || (!startedWithoutConsole && !ownsConsole())) {
			return;
		}

		if (discard == -1 && _sopen_s(&discard, "NUL", _O_WRONLY | _O_NOINHERIT, _SH_DENYNO, 0) != 0) {
			return;
		}
		std::array<int, 2> pipe {};
		if (_pipe(pipe.data(), 64 * 1024, _O_BINARY | _O_NOINHERIT) != 0) {
			return;
		}
		// The reader comes first: a full pipe would block whoever prints.
		reader = std::jthread([descriptor = pipe[0]] { readOutput(descriptor); });
		(void)_dup2(pipe[1], StandardOutput);
		(void)_dup2(pipe[1], StandardError);
		_close(pipe[1]);
		setOutputBuffering();

		(void)redirect(StandardInput, "NUL", _O_RDONLY);
		FreeConsole();
		taken = true;
	}

	void ConsoleTakeover::giveBack() {
		if (!std::exchange(taken, false) && !startedWithoutConsole) {
			return;
		}

		const bool hasConsole = AllocConsole() != 0;
		for (const int descriptor : { StandardOutput, StandardError }) {
			// Neither may stay on the pipe: its reader only ends when the last writer is gone.
			if (!hasConsole || !redirect(descriptor, "CONOUT$", _O_WRONLY)) {
				(void)redirect(descriptor, "NUL", _O_WRONLY);
			}
		}
		if (hasConsole) {
			setOutputBuffering();
			(void)redirect(StandardInput, "CONIN$", _O_RDONLY);
			// A new console drops the handler that the runtime installed for the first one,
			// and without it Ctrl+C or the X would end the process before it saves.
			SetConsoleCtrlHandler(raiseConsoleSignal, TRUE);
			// The console sink of spdlog still holds the handle of the first console.
			printLogToStandardOutput();
		}
	}
}
