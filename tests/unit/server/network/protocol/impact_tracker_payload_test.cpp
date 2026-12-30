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

#include "server/network/protocol/impact_tracker_payload.hpp"

namespace {
	void expectBytes(NetworkMessage &msg, std::initializer_list<uint8_t> bytes) {
		ASSERT_EQ(bytes.size(), msg.getLength());
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
		for (const auto byte : bytes) {
			EXPECT_EQ(byte, msg.getByte());
		}
	}
}

TEST(ImpactTrackerPayloadTest, WritesHealing) {
	NetworkMessage msg;
	ImpactTrackerPayload::writeHeal(msg, 0x01020304);
	expectBytes(msg, { 0xCC, 0x00, 0x04, 0x03, 0x02, 0x01 });
}

TEST(ImpactTrackerPayloadTest, WritesBothPartsOfTheDamageForTheOfficialClient) {
	NetworkMessage physical;
	ImpactTrackerPayload::writeDamageDealt(physical, 457, 0, CIPBIA_ELEMENTAL_PHYSICAL);
	expectBytes(physical, { 0xCC, 0x01, 0xC9, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 });

	NetworkMessage both;
	ImpactTrackerPayload::writeDamageDealt(both, 457, 100, CIPBIA_ELEMENTAL_ICE);
	expectBytes(both, { 0xCC, 0x01, 0xC9, 0x01, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00, 0x04 });
}

TEST(ImpactTrackerPayloadTest, KeepsOneAmountForOTClient) {
	NetworkMessage msg;
	ImpactTrackerPayload::writeSingleDamageDealt(msg, 457, CIPBIA_ELEMENTAL_FIRE);
	expectBytes(msg, { 0xCC, 0x01, 0xC9, 0x01, 0x00, 0x00, 0x01 });
}

TEST(ImpactTrackerPayloadTest, SelectsTheFormatOfTheClient) {
	EXPECT_FALSE(ImpactTrackerPayload::readsSingleAmount(false, false, 0));
	EXPECT_TRUE(ImpactTrackerPayload::readsSingleAmount(true, false, 0));
	EXPECT_TRUE(ImpactTrackerPayload::readsSingleAmount(false, true, 0));
	EXPECT_TRUE(ImpactTrackerPayload::readsSingleAmount(false, false, 260));
}
