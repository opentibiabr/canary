/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "gui/theme.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <optional>
	#include <string_view>
#endif

/** Pieces that every theme of the server window shares. */
namespace gui {
	/** Shape beside a text, so that its color is never the only sign. */
	enum class Shape : uint8_t {
		Circle,
		Triangle,
		Diamond
	};

	struct Marker {
		Shape shape;
		ImVec4 color;
		bool isFilled = true;
	};

	struct ButtonSpec {
		const char* label;
		/** For a label that changes. Null uses the label. */
		const char* id = nullptr;
		/** Character of the icon font. */
		const char* icon = nullptr;
		Tone tone = Tone::Normal;
		/** Shows only the icon, and the label as a tooltip. */
		bool isIconOnly = false;
		/** Takes the whole line, with its content on the left. */
		bool fillsLine = false;
		std::optional<Marker> marker = {};
	};

	void textUnformatted(std::string_view text);
	void coloredText(const ImVec4 &color, std::string_view text);
	/** One line that ends with an ellipsis at the limit, and then has the whole text in a tooltip. */
	void clippedText(const ImVec4 &color, std::string_view text, float right);
	/** Bytes of the text before the character boundary that is nearest to the distance from its start. */
	[[nodiscard]] size_t offsetAt(std::string_view text, float distance);
	void drawMarker(const Marker &marker, const ImVec2 &center);

	[[nodiscard]] float buttonWidth(const ButtonSpec &spec);
	bool button(const ButtonSpec &spec);
	[[nodiscard]] float toggleWidth(const char* label);
	void toggle(const char* label, bool &value);
	void searchField(const char* hint, const char* icon, char* buffer, size_t size, float width);

	/** Keeps the next item in this line if it fits, or lets it start another one. */
	bool sameLineIfFits(float width);
	/** Places the next item so that it ends at the right edge. */
	void alignRight(float width);

	/** Child window with its own background. Always call ImGui::EndChild() after it. */
	void beginPanel(const char* name, const ImVec2 &size, const ImVec4 &background, const ImVec2 &padding, float rounding = 0.0F);

	/** Prepares the Canary symbol for both sizes. Call it once, before the first frame. */
	void loadSymbol(float scale);
	constexpr float SmallSymbol = 44.0F;
	constexpr float LargeSymbol = 104.0F;
	void drawSymbol(float size, bool isColored);
}
