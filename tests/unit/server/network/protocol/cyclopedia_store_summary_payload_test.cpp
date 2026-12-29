/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/cyclopedia_store_summary_payload.hpp"

TEST(CyclopediaStoreSummaryProtocolTest, SeparatesThePermanentWeeklySlotAtThe1530Boundary) {
	NetworkMessage msg;
	CyclopediaStoreSummaryProtocol::writeAccessState(msg, {
															  .preySlots = 1,
															  .preyWildcards = 0x22,
															  .permanentWeeklyTaskExpansion = true,
															  .collectionTokens = 0x44,
															  .charmExpansion = false,
															  .hirelings = 0x66,
														  });
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 0x22);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 0x44);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0x66);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaStoreSummaryProtocolTest, SaturatesWideSummaryAndHouseItemCounts) {
	NetworkMessage msg;
	CyclopediaStoreSummaryProtocol::writeAccessState(msg, {
															  .preyWildcards = 256,
															  .collectionTokens = 300,
															  .hirelings = std::numeric_limits<uint16_t>::max(),
														  });
	ASSERT_TRUE(CyclopediaStoreSummaryProtocol::writeHouseItems(msg, {
																		 { 0x1234, "Training Dummy", 300 },
																	 }));
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	ASSERT_EQ(msg.get<uint16_t>(), 1);
	EXPECT_EQ(msg.get<uint16_t>(), 0x1234);
	EXPECT_EQ(msg.getString(), "Training Dummy");
	EXPECT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaStoreSummaryProtocolTest, KeepsHouseItemCountAlignedWhenCapacityIsExhausted) {
	NetworkMessage msg;
	msg.addPaddingBytes(MAX_BODY_LENGTH - NetworkMessage::INITIAL_BUFFER_POSITION - 10);
	ASSERT_TRUE(CyclopediaStoreSummaryProtocol::writeHouseItems(msg, {
																		 { 0x1111, "A", 1 },
																		 { 0x2222, "This record no longer fits", 2 },
																	 }));

	msg.setBufferPosition(MAX_BODY_LENGTH - 10);
	ASSERT_EQ(msg.get<uint16_t>(), 1);
	EXPECT_EQ(msg.get<uint16_t>(), 0x1111);
	EXPECT_EQ(msg.getString(), "A");
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaStoreSummaryProtocolTest, IsRestrictedToTheCurrentPayloadProfile) {
	EXPECT_TRUE(CyclopediaStoreSummaryProtocol::supports(&ProtocolProfileRegistry::getCurrentProfile()));

	for (const auto profileId : {
			 ProtocolProfileId::Tibia1100,
			 ProtocolProfileId::Cipsoft860Vanilla,
			 ProtocolProfileId::Cipsoft860ExtendedAssets,
			 ProtocolProfileId::Cipsoft860CanaryExtended,
			 ProtocolProfileId::OTCv8Extended860,
		 }) {
		const auto* profile = ProtocolProfileRegistry::getProfile(profileId);
		ASSERT_NE(profile, nullptr);
		EXPECT_FALSE(CyclopediaStoreSummaryProtocol::supports(profile));
	}
}
