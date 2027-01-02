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
	#include <optional>
	#include <string>
	#include <string_view>
#endif

namespace MapDownload {

	[[nodiscard]] std::optional<std::string> extractCanaryReleaseTag(std::string_view mapDownloadUrl);

	// The tag of the Canary release that the address names, when it is not the release of this server.
	[[nodiscard]] std::optional<std::string> findOtherReleaseTag(std::string_view mapDownloadUrl, std::string_view serverVersion);

} // namespace MapDownload
