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
