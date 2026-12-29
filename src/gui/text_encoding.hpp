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
	#include <string>
	#include <string_view>
#endif

namespace gui {
	/** Returns the text unchanged when it is valid UTF-8, otherwise reads it as Latin-1, the encoding of the game client. */
	[[nodiscard]] std::string toUtf8(std::string_view text);

	/** Converts what the operator typed to the encoding of the game client. Characters it cannot show become '?'. */
	[[nodiscard]] std::string utf8ToLatin1(std::string_view text);
}
