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

#include "server/network/protocol/cyclopedia_consumables.hpp"

TEST(CyclopediaConsumablesProtocolTest, WritesEmptyCollectionWithoutConsumingNextPacket) {
	NetworkMessage msg;
	ASSERT_TRUE(CyclopediaConsumablesProtocol::write(msg, {}));
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaConsumablesProtocolTest, ConvertsAbsoluteExpirationsToBoundedRemainingSeconds) {
	EXPECT_EQ(CyclopediaConsumablesProtocol::remainingSeconds(999, 1000), 0U);
	EXPECT_EQ(CyclopediaConsumablesProtocol::remainingSeconds(1000, 1000), 0U);
	EXPECT_EQ(CyclopediaConsumablesProtocol::remainingSeconds(1120, 1000), 120U);
	EXPECT_EQ(
		CyclopediaConsumablesProtocol::remainingSeconds(std::numeric_limits<uint64_t>::max(), 0),
		std::numeric_limits<uint32_t>::max()
	);
}

TEST(CyclopediaConsumablesProtocolTest, WritesIdAndTimeAsUint32AtPacketBoundary) {
	NetworkMessage msg;
	ASSERT_TRUE(CyclopediaConsumablesProtocol::write(msg, { { 0x12345678, 0x90ABCDEF } }));
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.get<uint32_t>(), 0x12345678U);
	EXPECT_EQ(msg.get<uint32_t>(), 0x90ABCDEFU);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaConsumablesProtocolTest, WritesEffectAndCooldownCollectionsConsecutively) {
	NetworkMessage msg;
	ASSERT_TRUE(CyclopediaConsumablesProtocol::write(msg, { { 0x10203040, 120 } }));
	ASSERT_TRUE(CyclopediaConsumablesProtocol::write(msg, { { 0x50607080, 3600 }, { 0x90A0B0C0, 7200 } }));
	msg.addByte(0xEE);

	constexpr std::array<uint8_t, 27> expectedBytes = {
		0x01,
		0x40,
		0x30,
		0x20,
		0x10,
		0x78,
		0x00,
		0x00,
		0x00,
		0x02,
		0x80,
		0x70,
		0x60,
		0x50,
		0x10,
		0x0E,
		0x00,
		0x00,
		0xC0,
		0xB0,
		0xA0,
		0x90,
		0x20,
		0x1C,
		0x00,
		0x00,
		0xEE,
	};
	EXPECT_EQ(msg.getLength(), expectedBytes.size());
	EXPECT_TRUE(std::equal(expectedBytes.begin(), expectedBytes.end(), msg.getBuffer() + NetworkMessage::INITIAL_BUFFER_POSITION));

	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.get<uint32_t>(), 0x10203040U);
	EXPECT_EQ(msg.get<uint32_t>(), 120U);
	EXPECT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.get<uint32_t>(), 0x50607080U);
	EXPECT_EQ(msg.get<uint32_t>(), 3600U);
	EXPECT_EQ(msg.get<uint32_t>(), 0x90A0B0C0U);
	EXPECT_EQ(msg.get<uint32_t>(), 7200U);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaConsumablesProtocolTest, CapsCountAndPayloadAtUint8Limit) {
	std::vector<CyclopediaConsumablesProtocol::Entry> entries(256);
	for (std::size_t index = 0; index < entries.size(); ++index) {
		entries[index] = { static_cast<uint32_t>(index + 1), static_cast<uint32_t>(index + 1000) };
	}

	NetworkMessage msg;
	ASSERT_TRUE(CyclopediaConsumablesProtocol::write(msg, entries));
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	for (uint32_t index = 0; index < std::numeric_limits<uint8_t>::max(); ++index) {
		EXPECT_EQ(msg.get<uint32_t>(), index + 1);
		EXPECT_EQ(msg.get<uint32_t>(), index + 1000);
	}
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaConsumablesProtocolTest, RejectsACollectionWithoutLeavingAPartialCount) {
	NetworkMessage msg;
	while (msg.canAdd(1)) {
		msg.addByte(0xCC);
	}

	const auto position = msg.getBufferPosition();
	const auto length = msg.getLength();
	EXPECT_FALSE(CyclopediaConsumablesProtocol::write(msg, { { 1, 2 } }));
	EXPECT_EQ(msg.getBufferPosition(), position);
	EXPECT_EQ(msg.getLength(), length);
}
