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

#include "server/network/protocol/graphical_effects.hpp"

TEST(GraphicalEffectsProtocolTest, WritesSingleSoundAndPacketTerminator) {
	NetworkMessage msg;
	GraphicalEffectsProtocol::writeHeader(msg, Position(0x1234, 0x5678, 0x09));
	GraphicalEffectsProtocol::writeSound(msg, 0x02, 0xABCD);
	GraphicalEffectsProtocol::writeEnd(msg);
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 0x83);
	EXPECT_EQ(msg.getPosition(), Position(0x1234, 0x5678, 0x09));
	EXPECT_EQ(msg.getByte(), 0x06);
	EXPECT_EQ(msg.getByte(), 0x02);
	EXPECT_EQ(msg.get<uint16_t>(), 0xABCD);
	EXPECT_EQ(msg.getByte(), 0x00);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(GraphicalEffectsProtocolTest, WritesImmediateAndDelayedSoundRecordsInOrder) {
	NetworkMessage msg;
	GraphicalEffectsProtocol::writeHeader(msg, Position(100, 200, 7));
	GraphicalEffectsProtocol::writeSound(msg, 0x01, 0x1111);
	GraphicalEffectsProtocol::writeTimedSound(
		msg,
		GraphicalEffectsProtocol::SoundTiming::DELAYED,
		0x03,
		0x2222
	);
	GraphicalEffectsProtocol::writeEnd(msg);
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 0x83);
	EXPECT_EQ(msg.getPosition(), Position(100, 200, 7));
	EXPECT_EQ(msg.getByte(), 0x06);
	EXPECT_EQ(msg.getByte(), 0x01);
	EXPECT_EQ(msg.get<uint16_t>(), 0x1111);
	EXPECT_EQ(msg.getByte(), 0x07);
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(GraphicalEffectsProtocol::SoundTiming::DELAYED));
	EXPECT_EQ(msg.getByte(), 0x03);
	EXPECT_EQ(msg.get<uint16_t>(), 0x2222);
	EXPECT_EQ(msg.getByte(), 0x00);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}
