/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "map/world_map_build.hpp"

#include "lib/logging/in_memory_logger.hpp"

using WorldMapBuild::Result;

namespace {
	constexpr auto THAIS = "map/32256-32128/07.map";
	constexpr auto EDRON = "map/33152-31744/07.map";

	const std::string TEMPLE = "# area 32256,32128,7 size 128\n"
							   "32368-32370,32241 flags=pz 100\n"
							   "32369,32242 100 200(aid=5 text=\"a \\\"sign\\\"\\n(1)\")[201(count=3) 202[203]]\n";
	const std::string CASTLE = "# area 33152,31744,7 size 128\n"
							   "33170,31800 house=7 100\n"
							   "33171,31800 empty\n";
	const std::string WORLD = "magic 00000000\nversion 4\nsize 35143,34812\nitems 4,4\ndescription \"first editor\"\n"
							  "monsters \"otservbr-monster.xml\"\nnpcs \"otservbr-npc.xml\"\nhouses \"otservbr-house.xml\"\nzones \"otservbr-zones.xml\"\n"
							  "town 8 32369,32241,7 \"Thais\"\nwaypoint 32369,32241,7 \"temple\"\n";
	const std::string AREAS = "# names\n32256-32128 Thais City, Fibula\n33152-31744 Edron Castle\n";

	// What tools/worldmap builds from the same text, which tools/worldmap/test_worldmap.py uses too.
	constexpr std::string_view MAP_OF_THE_TOOL = "00000000fe00040000004789fc870400000004000000fe02010c00666972737420656469746f720b14006f7473657276"
												 "62722d6d6f6e737465722e786d6c1710006f747365727662722d6e70632e786d6c0d12006f747365727662722d686f75"
												 "73652e786d6c1812006f747365727662722d7a6f6e65732e786d6cfe04007e007d07fe0570f10301000000096400fffe"
												 "0571f10301000000096400fffe0571f2096400fe06c800040500060c006120227369676e220a283129fe06c9000f03ff"
												 "fe06ca00fe06cb00fffffffffe0572f10301000000096400fffffe040081007c07fe0e923807000000096400fffe0593"
												 "38fffffe0cfe0d0800000005005468616973717ef17d07fffffe0ffe10060074656d706c65717ef17d07ffffffff";

	std::string readBytes(const std::filesystem::path &path) {
		std::ifstream file(path, std::ios::binary);
		return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
	}

	std::string hexOf(std::string_view bytes) {
		std::string hex;
		for (const auto byte : bytes) {
			hex += fmt::format("{:02x}", static_cast<uint8_t>(byte));
		}
		return hex;
	}

	/// An object of appearances.dat: its id and, for ground items, the ground flag.
	std::string objectEntry(uint32_t id, bool ground) {
		std::string body { '\x08', static_cast<char>((id & 127) | 128), static_cast<char>(id >> 7), '\x1a' };
		body += ground ? std::string("\x04\x0a\x02\x08\x01", 5) : std::string(1, '\0');
		return std::string { '\x0a', static_cast<char>(body.size()) } + body;
	}
}

class WorldMapBuildTest : public ::testing::Test {
protected:
	void SetUp() override {
		InMemoryLogger::install(injector);
		previousContainer = DI::getTestContainer();
		DI::setTestContainer(&injector);

		static std::atomic_uint32_t number = 0;
		root = std::filesystem::path(::testing::TempDir()) / fmt::format("canary-world-map-{}-{}", std::chrono::steady_clock::now().time_since_epoch().count(), ++number);

		std::string objects;
		for (uint32_t id = 100; id <= 400; ++id) {
			objects += objectEntry(id, id == 100);
		}
		std::filesystem::create_directories(folder());
		std::ofstream(appearances(), std::ios::binary) << objects;

		write(THAIS, TEMPLE);
		write(EDRON, CASTLE);
		write("map/world.txt", WORLD);
		write("map/areas.txt", AREAS);
	}

	void TearDown() override {
		DI::setTestContainer(previousContainer);
		std::error_code ignored;
		std::filesystem::remove_all(folder(), ignored);
	}

	void write(const std::string &path, std::string_view text) const {
		const auto target = folder() / path;
		std::filesystem::create_directories(target.parent_path());
		std::ofstream(target, std::ios::binary) << text;
	}

	[[nodiscard]] Result prepare() const {
		return WorldMapBuild::prepare(mapFile(), appearances());
	}

	[[nodiscard]] size_t temporaryFiles() const {
		return std::ranges::count_if(std::filesystem::directory_iterator(folder()), [](const auto &entry) {
			return entry.path().extension() == ".tmp";
		});
	}

	[[nodiscard]] const std::filesystem::path &folder() const {
		return root;
	}

	[[nodiscard]] std::filesystem::path mapFile() const {
		return root / "otservbr.otbm";
	}

	[[nodiscard]] std::filesystem::path stateFile() const {
		return root / "otservbr.otbm.state";
	}

	[[nodiscard]] std::filesystem::path appearances() const {
		return root / "appearances.dat";
	}

	[[nodiscard]] InMemoryLogger &log() {
		return dynamic_cast<InMemoryLogger &>(injector.create<Logger &>());
	}

private:
	di::extension::injector<> injector {};
	di::extension::injector<>* previousContainer = nullptr;
	std::filesystem::path root;
};

TEST_F(WorldMapBuildTest, BuildsTheSameBytesAsTheMapTool) {
	EXPECT_EQ(Result::Built, prepare());
	EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
	EXPECT_EQ(0U, temporaryFiles());
}

TEST_F(WorldMapBuildTest, DoesNotBuildAgainWithoutAChange) {
	ASSERT_EQ(Result::Built, prepare());
	const auto built = std::filesystem::last_write_time(mapFile());

	EXPECT_EQ(Result::Ready, prepare());
	EXPECT_TRUE(built == std::filesystem::last_write_time(mapFile()));
}

TEST_F(WorldMapBuildTest, DoesNotBuildAgainWhenOnlyTheLineBreaksOrTheDatesChange) {
	ASSERT_EQ(Result::Built, prepare());
	std::string windows;
	for (const char letter : std::string_view(TEMPLE)) {
		if (letter == '\n') {
			windows += '\r';
		}
		windows += letter;
	}
	write(THAIS, windows);

	EXPECT_EQ(Result::Ready, prepare());
}

TEST_F(WorldMapBuildTest, BuildsAgainWhenTheTextChanges) {
	ASSERT_EQ(Result::Built, prepare());
	write(EDRON, CASTLE + "33172,31800 100\n");

	EXPECT_EQ(Result::Built, prepare());
	EXPECT_NE(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));

	write(EDRON, CASTLE);
	EXPECT_EQ(Result::Built, prepare());
	EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
}

TEST_F(WorldMapBuildTest, BuildsAgainWhenTheMapIsGone) {
	ASSERT_EQ(Result::Built, prepare());
	std::filesystem::remove(mapFile());

	EXPECT_EQ(Result::Built, prepare());
	EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
}

TEST_F(WorldMapBuildTest, KeepsAMapThatTheEditorSaved) {
	ASSERT_EQ(Result::Built, prepare());
	write("otservbr.otbm", "work of a person");
	EXPECT_EQ(Result::Kept, prepare());

	write(EDRON, CASTLE + "33172,31800 100\n");
	EXPECT_EQ(Result::Kept, prepare());
	EXPECT_EQ("work of a person", readBytes(mapFile()));
}

TEST_F(WorldMapBuildTest, KeepsAMapThatItDidNotBuild) {
	write("otservbr.otbm", "map of a release");

	EXPECT_EQ(Result::Kept, prepare());
	EXPECT_EQ("map of a release", readBytes(mapFile()));
}

TEST_F(WorldMapBuildTest, LeavesAFolderWithoutTheWholeTextAlone) {
	std::filesystem::remove_all(folder() / "map/33152-31744");
	EXPECT_EQ(Result::NoText, prepare());

	std::filesystem::remove_all(folder() / "map");
	EXPECT_EQ(Result::NoText, prepare());
	EXPECT_FALSE(std::filesystem::exists(mapFile()));
}

TEST_F(WorldMapBuildTest, LeavesOtherMapsAlone) {
	EXPECT_EQ(Result::NoText, WorldMapBuild::prepare(folder() / "another.otbm", appearances()));
	EXPECT_FALSE(std::filesystem::exists(folder() / "another.otbm"));
}

TEST_F(WorldMapBuildTest, KeepsTheLastMapWhenTheTextHasAMistake) {
	ASSERT_EQ(Result::Built, prepare());
	for (const auto* const mistake : { "33172,31800 banana\n", "33170,31800 100\n", "40000,31800 100\n", "<<<<<<< ours\n", "33172,31800 100", "33172,31800 flags=pz, 100\n", "33172,31800 zone=5, 100\n" }) {
		SCOPED_TRACE(mistake);
		write(EDRON, CASTLE + mistake);
		EXPECT_EQ(Result::Failed, prepare());
		EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
		EXPECT_EQ(0U, temporaryFiles());
	}

	write(EDRON, CASTLE);
	EXPECT_EQ(Result::Ready, prepare());
}

TEST_F(WorldMapBuildTest, KeepsTheLastMapWhenTheServerDoesNotOpenTheNewOne) {
	ASSERT_EQ(Result::Built, prepare());
	for (const auto &[good, bad] : { std::pair { "version 4", "version 6" }, std::pair { "items 4,4", "items 2,4" } }) {
		SCOPED_TRACE(bad);
		auto world = WORLD;
		write("map/world.txt", world.replace(world.find(good), std::string_view(good).size(), bad));
		EXPECT_EQ(Result::Failed, prepare());
		EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
	}
}

TEST_F(WorldMapBuildTest, KeepsTheLastMapWhenABlockIsInAnotherFolder) {
	write("map/33152-31744/06.map", "");
	ASSERT_EQ(Result::Built, prepare());
	for (const auto* const wrong : { "map/07.map", "map/33152-31744/old/07.map" }) {
		SCOPED_TRACE(wrong);
		write(wrong, CASTLE);
		std::filesystem::remove(folder() / EDRON);
		EXPECT_EQ(Result::Failed, prepare());
		EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
		std::filesystem::remove(folder() / wrong);
	}
}

TEST_F(WorldMapBuildTest, SaysWhenItLeavesAFileOut) {
	write("map/33152-31744/07.map.bak", CASTLE);

	EXPECT_EQ(Result::Built, prepare());
	EXPECT_TRUE(log().hasLogEntry("warning", "map/33152-31744/07.map.bak is not a file of the world text, so the map does not have what is in it"));
	EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
}

TEST_F(WorldMapBuildTest, SaysWhereTheNamesOfThePlacesHaveAConflict) {
	write("map/areas.txt", "<<<<<<< HEAD\n" + AREAS);

	EXPECT_EQ(Result::Failed, prepare());
	EXPECT_FALSE(std::filesystem::exists(mapFile()));
}

TEST_F(WorldMapBuildTest, KeepsAnEditorMapOfTheSameSize) {
	ASSERT_EQ(Result::Built, prepare());
	auto edited = readBytes(mapFile());
	edited.back() = '\0';
	write("otservbr.otbm", edited);
	std::filesystem::last_write_time(mapFile(), std::filesystem::last_write_time(mapFile()) + std::chrono::seconds(5));

	EXPECT_EQ(Result::Kept, prepare());
	EXPECT_TRUE(edited == readBytes(mapFile()));
}

TEST_F(WorldMapBuildTest, KnowsItsMapAfterOnlyTheDateChanged) {
	ASSERT_EQ(Result::Built, prepare());
	std::filesystem::last_write_time(mapFile(), std::filesystem::last_write_time(mapFile()) + std::chrono::seconds(5));
	const auto before = readBytes(stateFile());

	EXPECT_EQ(Result::Ready, prepare());
	EXPECT_NE(before, readBytes(stateFile()));
}

TEST_F(WorldMapBuildTest, KeepsAMapWithConflictsOfAnImport) {
	ASSERT_EQ(Result::Built, prepare());
	auto state = nlohmann::json::parse(readBytes(stateFile()));
	state["conflicts"] = { "otservbr.otbm" };
	write("otservbr.otbm.state", state.dump());
	write(EDRON, CASTLE + "33172,31800 100\n");

	EXPECT_EQ(Result::Kept, prepare());
	EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
}

TEST_F(WorldMapBuildTest, GoesOnAfterABuildThatWasStopped) {
	ASSERT_EQ(Result::Built, prepare());
	const auto oldMap = readBytes(mapFile());
	auto stopped = nlohmann::json::parse(readBytes(stateFile()));
	write(EDRON, CASTLE + "33172,31800 100\n");
	ASSERT_EQ(Result::Built, prepare());
	const auto newMap = readBytes(mapFile());
	stopped["next"] = nlohmann::json::parse(readBytes(stateFile()));

	// Stopped after the new map replaced the old one.
	write("otservbr.otbm.state", stopped.dump());
	EXPECT_EQ(Result::Ready, prepare());
	EXPECT_FALSE(nlohmann::json::parse(readBytes(stateFile())).contains("next")); // an editor may save the map from now on

	// Stopped before that.
	write("otservbr.otbm.state", stopped.dump());
	write("otservbr.otbm", oldMap);
	EXPECT_EQ(Result::Built, prepare());
	EXPECT_TRUE(newMap == readBytes(mapFile()));

	// Neither of the two maps: somebody edited it.
	write("otservbr.otbm.state", stopped.dump());
	write("otservbr.otbm", "work of a person");
	EXPECT_EQ(Result::Kept, prepare());
}

TEST_F(WorldMapBuildTest, RemovesWhatStoppedBuildsLeft) {
	write("otservbr.otbm.0123abcd.tmp", "old");
	write("otservbr.otbm.4567abcd.tmp", "another server builds now");
	write("otservbr.otbm.personal.tmp", "not of a build");
	for (const auto &place : { folder(), folder() / "map" }) {
		std::ofstream(place / std::filesystem::path(u8"\u5730\u56fe \u0105.txt")) << "a name that no code page has whole";
	}
	for (const auto* const name : { "otservbr.otbm.0123abcd.tmp", "otservbr.otbm.personal.tmp" }) {
		std::filesystem::last_write_time(folder() / name, std::filesystem::file_time_type::clock::now() - std::chrono::hours(2));
	}

	EXPECT_EQ(Result::Built, prepare());
	EXPECT_FALSE(std::filesystem::exists(folder() / "otservbr.otbm.0123abcd.tmp"));
	EXPECT_EQ(2U, temporaryFiles());
}

TEST_F(WorldMapBuildTest, AnEmptyFileAddsNothingToTheMap) {
	write("map/32512-32128/07.map", "");

	EXPECT_EQ(Result::Built, prepare());
	EXPECT_EQ(MAP_OF_THE_TOOL, hexOf(readBytes(mapFile())));
}
