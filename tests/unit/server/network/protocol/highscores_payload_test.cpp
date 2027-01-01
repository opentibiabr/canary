#include "pch.hpp"

#include <gtest/gtest.h>

#include "creatures/players/highscore_category.hpp"
#include "server/network/protocol/highscores_payload.hpp"

namespace {
	void rewind(NetworkMessage &msg) {
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	}

	void writeRequest(
		NetworkMessage &msg,
		HighscoreType_t type,
		const std::vector<HighscoreWorldType_t> &worldTypes,
		HighscoreBattlEyeType_t battlEyeType,
		uint16_t page,
		uint8_t entriesPerPage
	) {
		msg.addByte(static_cast<uint8_t>(type));
		msg.addByte(static_cast<uint8_t>(HighscoreCategories_t::MAGIC_LEVEL));
		msg.add<uint32_t>(0x10203040);
		msg.addString("Premium");
		ASSERT_TRUE(HighscoresPayload::writeFilters(msg, worldTypes, battlEyeType));
		if (type == HIGHSCORE_GETENTRIES) {
			msg.add<uint16_t>(page);
		}
		msg.addByte(entriesPerPage);
	}

	struct CharacterStub {
		uint32_t id = 0;
		std::string loyaltyTitle;
	};
}

TEST(HighscoresPayloadTest, ReadsZeroOneAndMultipleWorldTypeFilters) {
	const std::array selections {
		std::vector<HighscoreWorldType_t> {},
		std::vector { HighscoreWorldType_t::OptionalPvp },
		std::vector { HighscoreWorldType_t::OpenPvp, HighscoreWorldType_t::HardcorePvp, HighscoreWorldType_t::RetroHardcorePvp },
	};

	for (const auto &selection : selections) {
		NetworkMessage msg;
		writeRequest(msg, HIGHSCORE_GETENTRIES, selection, HighscoreBattlEyeType_t::Unprotected, 0, 31);
		rewind(msg);

		const auto request = HighscoresPayload::readRequest(msg);
		ASSERT_TRUE(request);
		EXPECT_EQ(HIGHSCORE_GETENTRIES, request->type);
		EXPECT_EQ(static_cast<uint8_t>(HighscoreCategories_t::MAGIC_LEVEL), request->category);
		EXPECT_EQ(0x10203040, request->vocation);
		EXPECT_EQ("Premium", request->worldName);
		EXPECT_EQ(selection, request->filters.worldTypes);
		EXPECT_EQ(HighscoreBattlEyeType_t::Unprotected, request->filters.battlEyeType);
		EXPECT_EQ(0, request->page);
		EXPECT_EQ(31, request->entriesPerPage);
		EXPECT_FALSE(msg.canRead(1));
	}

	EXPECT_EQ(1, HighscoresPayload::normalizePage(0));
	EXPECT_EQ(7, HighscoresPayload::normalizePage(7));
	EXPECT_EQ(5, HighscoresPayload::normalizeEntriesPerPage(0));
	EXPECT_EQ(5, HighscoresPayload::normalizeEntriesPerPage(5));
	EXPECT_EQ(30, HighscoresPayload::normalizeEntriesPerPage(31));
}

TEST(HighscoresPayloadTest, ReadsOurRankWithoutAConditionalPage) {
	NetworkMessage msg;
	writeRequest(msg, HIGHSCORE_OURRANK, {}, HighscoreBattlEyeType_t::Unspecified, 0xCAFE, 20);
	rewind(msg);

	const auto request = HighscoresPayload::readRequest(msg);
	ASSERT_TRUE(request);
	EXPECT_EQ(HIGHSCORE_OURRANK, request->type);
	EXPECT_EQ(1, request->page);
	EXPECT_EQ(20, request->entriesPerPage);
	EXPECT_TRUE(request->filters.worldTypes.empty());
	EXPECT_FALSE(msg.canRead(1));
}

TEST(HighscoresPayloadTest, RejectsEveryTruncationWithoutMovingTheCursor) {
	NetworkMessage complete;
	writeRequest(
		complete,
		HIGHSCORE_GETENTRIES,
		{ HighscoreWorldType_t::OpenPvp, HighscoreWorldType_t::RetroOpenPvp },
		HighscoreBattlEyeType_t::Protected,
		2,
		20
	);

	const auto* payload = complete.getBuffer() + NetworkMessage::INITIAL_BUFFER_POSITION;
	for (uint16_t availableBytes = 0; availableBytes < complete.getLength(); ++availableBytes) {
		NetworkMessage truncated;
		truncated.addBytes(reinterpret_cast<const char*>(payload), availableBytes);
		rewind(truncated);
		const auto initialPosition = truncated.getBufferPosition();

		EXPECT_FALSE(HighscoresPayload::readRequest(truncated)) << "available bytes: " << availableBytes;
		EXPECT_EQ(initialPosition, truncated.getBufferPosition()) << "available bytes: " << availableBytes;
	}
}

TEST(HighscoresPayloadTest, RejectsInvalidDiscriminatorsAndTrailingBytes) {
	const auto expectRejected = [](NetworkMessage &msg) {
		rewind(msg);
		const auto initialPosition = msg.getBufferPosition();
		EXPECT_FALSE(HighscoresPayload::readRequest(msg));
		EXPECT_EQ(initialPosition, msg.getBufferPosition());
	};

	NetworkMessage invalidType;
	writeRequest(invalidType, static_cast<HighscoreType_t>(2), {}, HighscoreBattlEyeType_t::Unspecified, 1, 20);
	expectRejected(invalidType);

	const auto writePrefix = [](NetworkMessage &msg) {
		msg.addByte(HIGHSCORE_GETENTRIES);
		msg.addByte(static_cast<uint8_t>(HighscoreCategories_t::EXPERIENCE));
		msg.add<uint32_t>(0xFFFFFFFF);
		msg.addString("");
	};

	NetworkMessage tooManyWorldTypes;
	writePrefix(tooManyWorldTypes);
	tooManyWorldTypes.addByte(HighscoresPayload::MAX_WORLD_TYPES + 1);
	tooManyWorldTypes.addByte(static_cast<uint8_t>(HighscoreBattlEyeType_t::Unspecified));
	tooManyWorldTypes.add<uint16_t>(1);
	tooManyWorldTypes.addByte(20);
	expectRejected(tooManyWorldTypes);

	NetworkMessage invalidWorldType;
	writePrefix(invalidWorldType);
	invalidWorldType.addByte(1);
	invalidWorldType.addByte(HighscoresPayload::MAX_WORLD_TYPES);
	invalidWorldType.addByte(static_cast<uint8_t>(HighscoreBattlEyeType_t::Unspecified));
	invalidWorldType.add<uint16_t>(1);
	invalidWorldType.addByte(20);
	expectRejected(invalidWorldType);

	NetworkMessage invalidBattlEye;
	writePrefix(invalidBattlEye);
	invalidBattlEye.addByte(0);
	invalidBattlEye.addByte(static_cast<uint8_t>(HighscoreBattlEyeType_t::Unprotected) + 1);
	invalidBattlEye.add<uint16_t>(1);
	invalidBattlEye.addByte(20);
	expectRejected(invalidBattlEye);

	NetworkMessage trailing;
	writeRequest(trailing, HIGHSCORE_GETENTRIES, {}, HighscoreBattlEyeType_t::Unspecified, 1, 20);
	trailing.addByte(0xA5);
	expectRejected(trailing);
}

TEST(HighscoresPayloadTest, ReadsTheRequestOfA1532ClientWithoutABattlEyeFilter) {
	// The bytes the 15.32 client sends when the player opens the highscores window.
	NetworkMessage msg;
	msg.addByte(0x00);
	msg.addByte(0x00);
	msg.add<uint32_t>(0xFFFFFFFF);
	msg.addString("OWN");
	msg.addByte(0x00);
	msg.addByte(0xFF);
	msg.add<uint16_t>(1);
	msg.addByte(20);
	rewind(msg);

	const auto request = HighscoresPayload::readRequest(msg);
	ASSERT_TRUE(request);
	EXPECT_EQ("OWN", request->worldName);
	EXPECT_TRUE(request->filters.worldTypes.empty());
	EXPECT_EQ(HighscoreBattlEyeType_t::Unspecified, request->filters.battlEyeType);
	EXPECT_EQ(1, request->page);
	EXPECT_EQ(20, request->entriesPerPage);
}

TEST(HighscoresPayloadTest, WritesTheNumbersA1532ClientKnows) {
	NetworkMessage msg;
	ASSERT_TRUE(HighscoresPayload::writeFilters(msg, {}, HighscoreBattlEyeType_t::Unspecified));
	HighscoresPayload::writeResultMetadata(msg, { .valueType = HighscoreValueType_t::Points });
	HighscoresPayload::writeResultMetadata(msg, { .valueType = HighscoreValueType_t::SkillLevel });
	rewind(msg);

	for (const uint8_t expected : { 0, 0xFF, 0xFF, 0, 1, 0xFF, 0, 0 }) {
		EXPECT_EQ(expected, msg.getByte());
	}
}

TEST(HighscoresPayloadTest, WritesFiltersWithoutCrossingTheNextBoundary) {
	const std::vector worldTypes {
		HighscoreWorldType_t::OpenPvp,
		HighscoreWorldType_t::RetroOpenPvp,
		HighscoreWorldType_t::RetroHardcorePvp,
	};

	NetworkMessage msg;
	ASSERT_TRUE(HighscoresPayload::writeFilters(msg, worldTypes, HighscoreBattlEyeType_t::InitiallyProtected));
	msg.addByte(0xA5);
	rewind(msg);

	const auto filters = HighscoresPayload::readFilters(msg);
	ASSERT_TRUE(filters);
	EXPECT_EQ(worldTypes, filters->worldTypes);
	EXPECT_EQ(HighscoreBattlEyeType_t::InitiallyProtected, filters->battlEyeType);
	EXPECT_EQ(0xA5, msg.getByte());
	EXPECT_FALSE(msg.canRead(1));

	NetworkMessage invalid;
	const auto initialPosition = invalid.getBufferPosition();
	EXPECT_FALSE(HighscoresPayload::writeFilters(invalid, { static_cast<HighscoreWorldType_t>(HighscoresPayload::MAX_WORLD_TYPES) }, HighscoreBattlEyeType_t::Unspecified));
	EXPECT_EQ(initialPosition, invalid.getBufferPosition());
	EXPECT_EQ(0, invalid.getLength());
}

TEST(HighscoresPayloadTest, WritesCurrentRowLoyaltyAndCategoryTypeBeforeTheNextField) {
	const std::vector<CharacterStub> characters {
		{ 10, "" },
		{ 20, "Sentinel of Tibia" },
		{ 30, "" },
	};
	const auto metadata = HighscoresPayload::deriveResultMetadata(characters, 20, HighscoreValueType_t::SkillLevel);
	EXPECT_EQ(1, metadata.currentCharacterIndex);
	EXPECT_TRUE(metadata.showLoyaltyTitle);
	EXPECT_EQ(HighscoreValueType_t::SkillLevel, metadata.valueType);

	NetworkMessage msg;
	HighscoresPayload::writeResultMetadata(msg, metadata);
	msg.add<uint32_t>(0x10203040);
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(1, msg.getByte());
	EXPECT_EQ(1, msg.getByte());
	EXPECT_EQ(static_cast<uint8_t>(HighscoreValueType_t::SkillLevel), msg.getByte());
	EXPECT_EQ(0x10203040, msg.get<uint32_t>());
	EXPECT_EQ(0xA5, msg.getByte());
	EXPECT_FALSE(msg.canRead(1));

	const auto missing = HighscoresPayload::deriveResultMetadata(characters, 99, HighscoreValueType_t::Points);
	EXPECT_EQ(HighscoresPayload::NO_CURRENT_CHARACTER, missing.currentCharacterIndex);
	EXPECT_TRUE(missing.showLoyaltyTitle);
	EXPECT_EQ(HighscoreValueType_t::Points, missing.valueType);
}

TEST(HighscoresPayloadTest, PreservesPointsAndSkillLevelCategoryDiscriminators) {
	const HighscoreCategory experience {
		"Experience Points",
		static_cast<uint8_t>(HighscoreCategories_t::EXPERIENCE),
		HighscoreValueType_t::Points,
	};
	const HighscoreCategory magicLevel {
		"Magic Level",
		static_cast<uint8_t>(HighscoreCategories_t::MAGIC_LEVEL),
		HighscoreValueType_t::SkillLevel,
	};

	EXPECT_EQ(1, static_cast<uint8_t>(experience.m_valueType));
	EXPECT_EQ(0, static_cast<uint8_t>(magicLevel.m_valueType));
}
