/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "map/map_download.hpp"

TEST(MapDownloadTest, ExtractsCanaryReleaseTag) {
	const auto releaseTag = MapDownload::extractCanaryReleaseTag("https://github.com/opentibiabr/canary/releases/download/v3.5.0/otservbr.otbm");

	ASSERT_TRUE(releaseTag);
	EXPECT_EQ("v3.5.0", *releaseTag);
}

TEST(MapDownloadTest, IgnoresCustomDownloadUrlWhenExtractingCanaryReleaseTag) {
	EXPECT_FALSE(MapDownload::extractCanaryReleaseTag("https://example.org/maps/otservbr.otbm"));
}

TEST(MapDownloadTest, FindsTheTagOfAnotherRelease) {
	const auto tag = MapDownload::findOtherReleaseTag("https://github.com/opentibiabr/canary/releases/download/v3.4.0/otservbr.otbm", "3.5.0");

	ASSERT_TRUE(tag);
	EXPECT_EQ("v3.4.0", *tag);
}

TEST(MapDownloadTest, AcceptsTheReleaseOfTheServerAndCustomUrls) {
	EXPECT_FALSE(MapDownload::findOtherReleaseTag("https://github.com/opentibiabr/canary/releases/download/v3.5.0/otservbr.otbm", "3.5.0"));
	EXPECT_FALSE(MapDownload::findOtherReleaseTag("https://example.org/maps/otservbr.otbm", "3.5.0"));
}
