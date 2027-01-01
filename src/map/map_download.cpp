/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "map/map_download.hpp"

namespace {

	constexpr std::string_view CANARY_RELEASE_MAP_URL_PREFIX = "https://github.com/opentibiabr/canary/releases/download/";

} // namespace

namespace MapDownload {

	std::optional<std::string> extractCanaryReleaseTag(const std::string_view mapDownloadUrl) {
		const auto tagStart = mapDownloadUrl.find(CANARY_RELEASE_MAP_URL_PREFIX);
		if (tagStart == std::string_view::npos) {
			return std::nullopt;
		}

		const auto tagValueStart = tagStart + CANARY_RELEASE_MAP_URL_PREFIX.size();
		const auto tagValueEnd = mapDownloadUrl.find('/', tagValueStart);
		if (tagValueEnd == std::string_view::npos || tagValueEnd == tagValueStart) {
			return std::nullopt;
		}

		return std::string(mapDownloadUrl.substr(tagValueStart, tagValueEnd - tagValueStart));
	}

	std::optional<std::string> findOtherReleaseTag(const std::string_view mapDownloadUrl, const std::string_view serverVersion) {
		auto tag = extractCanaryReleaseTag(mapDownloadUrl);
		if (!tag || (tag->starts_with('v') && std::string_view(*tag).substr(1) == serverVersion)) {
			return std::nullopt;
		}
		return tag;
	}

} // namespace MapDownload
