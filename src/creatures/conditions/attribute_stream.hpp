/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"
#include "io/fileloader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <type_traits>
#endif

// The type is part of the format saved in the database, so it is never deduced: callers have to write it.
template <typename T>
void writeAttribute(PropWriteStream &stream, ConditionAttr_t attribute, std::type_identity_t<T> value) {
	stream.write<uint8_t>(attribute);
	stream.write<T>(value);
}

// Reads the next attribute only when it is the expected one.
template <typename T>
bool readAttribute(PropStream &stream, ConditionAttr_t expected, std::type_identity_t<T> &value) {
	uint8_t attribute;
	return stream.read<uint8_t>(attribute) && attribute == expected && stream.read<T>(value);
}
