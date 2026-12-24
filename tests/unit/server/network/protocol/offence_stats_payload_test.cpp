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

#include "server/network/message/networkmessage.hpp"
#include "server/network/protocol/offence_stats_payload.hpp"

TEST(OffenceStatsPayloadTest, ReportsStrikeEnhancementOnlyForCriticalChance) {
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getStrikeEnhancementCritical(true, true), 0.05);
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getStrikeEnhancementCritical(true, false), 0.0);
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getStrikeEnhancementCritical(false, true), 0.0);
}

TEST(OffenceStatsPayloadTest, CalculatesMixedElementalConversion) {
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getElementalDamageConversion(25, 100), 0.25);
}

TEST(OffenceStatsPayloadTest, PreservesFullyElementalWeapons) {
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getElementalDamageConversion(50, 50), 1.0);
}

TEST(OffenceStatsPayloadTest, RejectsInvalidInputsAndClampsTheRatio) {
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getElementalDamageConversion(0, 50), 0.0);
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getElementalDamageConversion(50, 0), 0.0);
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getElementalDamageConversion(-1, 50), 0.0);
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getElementalDamageConversion(50, -1), 0.0);
	EXPECT_DOUBLE_EQ(OffenceStatsPayload::getElementalDamageConversion(75, 50), 1.0);
}

TEST(OffenceStatsPayloadTest, KeepsTheConversionAtTheExpectedPacketBoundary) {
	NetworkMessage msg;
	msg.addDouble(OffenceStatsPayload::getElementalDamageConversion(50, 50));
	msg.addByte(0x07);
	msg.addByte(0xA5);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_DOUBLE_EQ(msg.getDouble(), 1.0);
	EXPECT_EQ(msg.getByte(), 0x07);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(OffenceStatsPayloadTest, WritesFlatDamageHealingSourcesAtTheAttackBoundary) {
	NetworkMessage msg;
	const FlatDamageHealing::Stats stats {
		.total = 0x1111,
		.base = 0x2222,
		.wheel = 0x3333,
	};
	OffenceStatsPayload::writeFlatDamageHealing(msg, stats);
	msg.add<uint16_t>(0x4444); // AttackTotal follows this source group.
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.get<uint16_t>(), 0x1111);
	EXPECT_EQ(msg.get<uint16_t>(), 0x2222);
	EXPECT_EQ(msg.get<uint16_t>(), 0x3333);
	EXPECT_EQ(msg.get<uint16_t>(), 0x4444);
	EXPECT_FALSE(msg.canRead(1));
}
