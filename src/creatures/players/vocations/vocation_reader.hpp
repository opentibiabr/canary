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
	#include <cstdint>
	#include <map>
#endif

namespace pugi {
	class xml_document;
}

struct VocationData;

// The vocations of a document with the format of vocations.xml, by id. What is wrong is logged, and it never stops the rest.
[[nodiscard]] std::map<uint16_t, VocationData> readVocations(const pugi::xml_document &document);
