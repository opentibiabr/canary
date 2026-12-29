/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/text_encoding.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <optional>
#endif

namespace gui {
	namespace {
		/** Decodes the code point at the position and advances past it. Leaves the position alone when the sequence is invalid. */
		std::optional<uint32_t> decodeUtf8(std::string_view text, size_t &position) {
			const auto lead = static_cast<uint8_t>(text[position]);
			size_t length = 1;
			uint32_t codePoint = lead;
			uint32_t smallest = 0;
			if (lead >= 0x80) {
				if (lead >= 0xC0 && lead < 0xE0) {
					length = 2;
					codePoint = lead & 0x1F;
					smallest = 0x80;
				} else if (lead >= 0xE0 && lead < 0xF0) {
					length = 3;
					codePoint = lead & 0x0F;
					smallest = 0x800;
				} else if (lead >= 0xF0 && lead < 0xF8) {
					length = 4;
					codePoint = lead & 0x07;
					smallest = 0x10000;
				} else {
					return std::nullopt;
				}
			}

			if (length > text.size() - position) {
				return std::nullopt;
			}
			for (size_t offset = 1; offset < length; ++offset) {
				const auto next = static_cast<uint8_t>(text[position + offset]);
				if ((next & 0xC0) != 0x80) {
					return std::nullopt;
				}
				codePoint = (codePoint << 6) | (next & 0x3F);
			}
			if (codePoint < smallest || codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF)) {
				return std::nullopt;
			}

			position += length;
			return codePoint;
		}

		bool isValidUtf8(std::string_view text) {
			size_t position = 0;
			while (position < text.size()) {
				if (!decodeUtf8(text, position)) {
					return false;
				}
			}
			return true;
		}
	}

	std::string toUtf8(std::string_view text) {
		if (isValidUtf8(text)) {
			return std::string(text);
		}

		std::string converted;
		converted.reserve(text.size() * 2);
		for (const char character : text) {
			const auto byte = static_cast<uint8_t>(character);
			if (byte < 0x80) {
				converted.push_back(character);
			} else {
				converted.push_back(static_cast<char>(0xC0 | (byte >> 6)));
				converted.push_back(static_cast<char>(0x80 | (byte & 0x3F)));
			}
		}
		return converted;
	}

	std::string utf8ToLatin1(std::string_view text) {
		std::string converted;
		converted.reserve(text.size());
		size_t position = 0;
		while (position < text.size()) {
			const auto codePoint = decodeUtf8(text, position);
			if (!codePoint) {
				++position;
			}
			converted.push_back(codePoint && *codePoint <= 0xFF ? static_cast<char>(*codePoint) : '?');
		}
		return converted;
	}
}
