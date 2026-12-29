/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/widgets.hpp"

#include "gui/window_backend.hpp"

#include <imgui_internal.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <cmath>
	#include <cstdint>
#endif

namespace gui {
	namespace {
		constexpr float MarkerRadius = 4.5F;
		constexpr float IconGap = 8.0F;

		struct SymbolRects {
			ImFontAtlasRectId colored = ImFontAtlasRectId_Invalid;
			ImFontAtlasRectId gray = ImFontAtlasRectId_Invalid;
		};
		SymbolRects smallSymbol;
		SymbolRects largeSymbol;

		ImFontAtlasRectId addToAtlas(const std::vector<uint8_t> &pixels, int size) {
			auto* atlas = ImGui::GetIO().Fonts;
			ImFontAtlasRect rect;
			const auto id = atlas->AddCustomRect(size, size, &rect);
			if (id == ImFontAtlasRectId_Invalid || atlas->TexData->Format != ImTextureFormat_RGBA32) {
				return ImFontAtlasRectId_Invalid;
			}
			const auto rowSize = static_cast<size_t>(size) * 4;
			for (int row = 0; row < size; ++row) {
				std::copy_n(pixels.data() + rowSize * static_cast<size_t>(row), rowSize, static_cast<uint8_t*>(atlas->TexData->GetPixelsAt(rect.x, rect.y + row)));
			}
			return id;
		}

		SymbolRects addSymbol(int size) {
			auto pixels = WindowBackend::loadSymbol(size);
			if (pixels.empty()) {
				return {};
			}
			SymbolRects rects;
			rects.colored = addToAtlas(pixels, size);
			for (size_t pixel = 0; pixel < pixels.size(); pixel += 4) {
				const auto luminance = static_cast<uint8_t>((pixels[pixel] * 54 + pixels[pixel + 1] * 183 + pixels[pixel + 2] * 19) >> 8);
				std::fill_n(pixels.begin() + static_cast<std::ptrdiff_t>(pixel), 3, luminance);
				pixels[pixel + 3] = static_cast<uint8_t>(pixels[pixel + 3] * 6 / 10);
			}
			rects.gray = addToAtlas(pixels, size);
			return rects;
		}

		bool showsIcon(const ButtonSpec &spec) {
			return spec.icon && fonts().icons;
		}

		bool showsLabel(const ButtonSpec &spec) {
			return !spec.isIconOnly || !showsIcon(spec);
		}

		float leadingWidth(const ButtonSpec &spec) {
			if (showsIcon(spec)) {
				return px(IconSize);
			}
			return spec.marker ? px(MarkerRadius * 2.0F) : 0.0F;
		}

		float contentWidth(const ButtonSpec &spec) {
			const float leading = leadingWidth(spec);
			if (!showsLabel(spec)) {
				return leading;
			}
			return leading + (leading > 0.0F ? px(IconGap) : 0.0F) + ImGui::CalcTextSize(spec.label).x;
		}

		void drawIcon(const char* icon, const ImVec2 &position, const ImVec4 &color) {
			ImGui::GetWindowDrawList()->AddText(fonts().icons, px(IconSize), position, ImGui::GetColorU32(color), icon);
		}
	}

	void textUnformatted(std::string_view text) {
		ImGui::TextUnformatted(text.data(), text.data() + text.size());
	}

	void coloredText(const ImVec4 &color, std::string_view text) {
		ImGui::PushStyleColor(ImGuiCol_Text, color);
		textUnformatted(text);
		ImGui::PopStyleColor();
	}

	size_t offsetAt(std::string_view text, float distance) {
		const auto* begin = text.data();
		const auto* nearest = begin;
		const float halfCharacter = ImGui::CalcTextSize("0").x / 2.0F;
		ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), std::max(distance + halfCharacter, 0.0F), 0.0F, begin, begin + text.size(), &nearest);
		return static_cast<size_t>(nearest - begin);
	}

	void clippedText(const ImVec4 &color, std::string_view text, float right) {
		const auto* begin = text.data();
		const auto* end = begin + text.size();
		const auto size = ImGui::CalcTextSize(begin, end);
		const auto position = ImGui::GetCursorScreenPos();
		const float width = std::max(right - position.x, 0.0F);
		if (size.x <= width) {
			coloredText(color, text);
			return;
		}
		ImGui::PushStyleColor(ImGuiCol_Text, color);
		ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), position, { right, position.y + size.y }, right, begin, end, &size);
		ImGui::PopStyleColor();
		ImGui::Dummy({ width, size.y });
		ImGui::SetItemTooltip("%.*s", static_cast<int>(text.size()), begin);
	}

	void drawMarker(const Marker &marker, const ImVec2 &center) {
		auto* drawList = ImGui::GetWindowDrawList();
		const auto color = ImGui::GetColorU32(marker.color);
		const float radius = px(MarkerRadius);
		int sides = 0;
		float angle = 0.0F;
		if (marker.shape == Shape::Circle) {
			sides = 16;
		} else if (marker.shape == Shape::Triangle) {
			sides = 3;
			angle = -IM_PI / 2.0F;
		} else {
			sides = 4;
		}
		for (int side = 0; side < sides; ++side) {
			const float direction = angle + IM_PI * 2.0F * static_cast<float>(side) / static_cast<float>(sides);
			drawList->PathLineTo({ center.x + std::cos(direction) * radius, center.y + std::sin(direction) * radius });
		}
		if (marker.isFilled) {
			drawList->PathFillConvex(color);
		} else {
			drawList->PathStroke(color, ImDrawFlags_Closed, px(1.4F));
		}
	}

	float buttonWidth(const ButtonSpec &spec) {
		return showsLabel(spec) ? contentWidth(spec) + ImGui::GetStyle().FramePadding.x * 2.0F : ImGui::GetFrameHeight();
	}

	bool button(const ButtonSpec &spec) {
		const auto &colors = palette().buttons[static_cast<size_t>(spec.tone)];
		const ImVec2 size { spec.fillsLine ? ImGui::GetContentRegionAvail().x : buttonWidth(spec), ImGui::GetFrameHeight() };

		ImGui::PushID(spec.id ? spec.id : spec.label);
		ImGui::PushStyleColor(ImGuiCol_Button, colors.idle);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colors.hovered);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, colors.active);
		const bool pressed = ImGui::Button("##button", size);
		ImGui::PopStyleColor(3);
		ImGui::PopID();

		const auto corner = ImGui::GetItemRectMin();
		const float middle = corner.y + size.y / 2.0F;
		float x = corner.x + (spec.fillsLine ? ImGui::GetStyle().FramePadding.x : (size.x - contentWidth(spec)) / 2.0F);
		if (showsIcon(spec)) {
			drawIcon(spec.icon, { x, middle - px(IconSize) / 2.0F }, colors.text);
		} else if (spec.marker) {
			drawMarker(*spec.marker, { x + px(MarkerRadius), middle });
		}
		if (const float leading = leadingWidth(spec); leading > 0.0F) {
			x += leading + px(IconGap);
		}
		if (showsLabel(spec)) {
			ImGui::GetWindowDrawList()->AddText({ x, middle - ImGui::GetFontSize() / 2.0F }, ImGui::GetColorU32(colors.text), spec.label);
		} else {
			ImGui::SetItemTooltip("%s", spec.label);
		}
		return pressed;
	}

	float toggleWidth(const char* label) {
		return px(28.0F + IconGap) + ImGui::CalcTextSize(label).x;
	}

	void toggle(const char* label, bool &value) {
		const float height = ImGui::GetFrameHeight();
		if (ImGui::InvisibleButton(label, { toggleWidth(label), height }, ImGuiButtonFlags_EnableNav)) {
			value = !value;
		}

		const auto &colors = palette();
		const auto corner = ImGui::GetItemRectMin();
		const float middle = corner.y + height / 2.0F;
		const float radius = px(8.0F);
		auto* drawList = ImGui::GetWindowDrawList();
		drawList->AddRectFilled({ corner.x, middle - radius }, { corner.x + px(28.0F), middle + radius }, ImGui::GetColorU32(value ? colors.accent : colors.muted), radius);
		drawList->AddCircleFilled({ corner.x + (value ? px(20.0F) : radius), middle }, px(6.0F), ImGui::GetColorU32(value ? colors.onAccent : colors.window));
		drawList->AddText({ corner.x + px(28.0F + IconGap), middle - ImGui::GetFontSize() / 2.0F }, ImGui::GetColorU32(colors.text), label);
	}

	void searchField(const char* hint, const char* icon, char* buffer, size_t size, float width) {
		const float iconSpace = fonts().icons ? px(IconSize + IconGap) : 0.0F;
		const auto padding = ImGui::GetStyle().FramePadding;
		ImGui::SetNextItemWidth(width);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padding.x + iconSpace, padding.y));
		ImGui::InputTextWithHint("##search", hint, buffer, size);
		ImGui::PopStyleVar();
		if (fonts().icons) {
			const auto corner = ImGui::GetItemRectMin();
			drawIcon(icon, { corner.x + padding.x, corner.y + (ImGui::GetItemRectSize().y - px(IconSize)) / 2.0F }, palette().muted);
		}
	}

	bool sameLineIfFits(float width) {
		const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		const bool fits = ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= right;
		if (fits) {
			ImGui::SameLine();
		}
		return fits;
	}

	void alignRight(float width) {
		ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width));
	}

	void beginPanel(const char* name, const ImVec2 &size, const ImVec4 &background, const ImVec2 &padding, float rounding) {
		ImGui::PushStyleColor(ImGuiCol_ChildBg, background);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, rounding);
		ImGui::BeginChild(name, size, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();
	}

	void loadSymbol(float scale) {
		smallSymbol = addSymbol(static_cast<int>(std::lround(SmallSymbol * scale)));
		largeSymbol = addSymbol(static_cast<int>(std::lround(LargeSymbol * scale)));
	}

	void drawSymbol(float size, bool isColored) {
		const auto &rects = size > SmallSymbol ? largeSymbol : smallSymbol;
		// The atlas moves its content when it grows, so the place is only valid now.
		ImFontAtlasRect rect;
		const auto id = isColored ? rects.colored : rects.gray;
		const ImVec2 area { px(size), px(size) };
		if (id != ImFontAtlasRectId_Invalid && ImGui::GetIO().Fonts->GetCustomRect(id, &rect)) {
			ImGui::Image(ImGui::GetIO().Fonts->TexRef, area, rect.uv0, rect.uv1);
		} else {
			ImGui::Dummy(area);
		}
	}
}
