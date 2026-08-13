#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/message/networkmessage.hpp"
#include "server/network/protocol/inventory_ids_payload.hpp"

namespace {
	uint32_t readCompactCount(NetworkMessage &msg) {
		const uint8_t first = msg.getByte();
		const uint8_t byteCount = static_cast<uint8_t>(1U << (first >> 6U));
		uint32_t value = static_cast<uint32_t>(first & 0x3FU) << ((byteCount - 1U) * 8U);
		for (uint8_t index = 1; index < byteCount; ++index) {
			value |= static_cast<uint32_t>(msg.getByte()) << ((byteCount - index - 1U) * 8U);
		}
		return value;
	}
}

TEST(InventoryIdsPayloadTest, MatchesCompactCountThresholds) {
	EXPECT_EQ(InventoryIdsPayload::encodedCountSize(0), 1);
	EXPECT_EQ(InventoryIdsPayload::encodedCountSize(0x3F), 1);
	EXPECT_EQ(InventoryIdsPayload::encodedCountSize(0x40), 2);
	EXPECT_EQ(InventoryIdsPayload::encodedCountSize(0x3FFF), 2);
	EXPECT_EQ(InventoryIdsPayload::encodedCountSize(0x4000), 4);
	EXPECT_EQ(InventoryIdsPayload::encodedCountSize(0x3FFFFFFF), 4);
	EXPECT_FALSE(InventoryIdsPayload::encodedCountSize(0x40000000));
}

TEST(InventoryIdsPayloadTest, WritesCompleteRecordsAndPreservesNextPacketBoundary) {
	constexpr std::array<uint32_t, 6> amounts = {
		0,
		0x3F,
		0x40,
		0x3FFF,
		0x4000,
		0x3FFFFFFF,
	};

	NetworkMessage msg;
	InventoryIdsPayload::Writer writer(msg);
	for (size_t index = 0; index < amounts.size(); ++index) {
		EXPECT_EQ(writer.add(static_cast<uint16_t>(1000 + index), static_cast<uint8_t>(index), amounts[index]), InventoryIdsPayload::AddRecordResult::Added);
	}
	writer.finish();
	msg.addByte(0xA5);

	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	EXPECT_EQ(msg.getByte(), InventoryIdsPayload::OPCODE);
	ASSERT_EQ(msg.get<uint16_t>(), amounts.size());
	for (size_t index = 0; index < amounts.size(); ++index) {
		EXPECT_EQ(msg.get<uint16_t>(), 1000 + index);
		EXPECT_EQ(msg.getByte(), index);
		EXPECT_EQ(readCompactCount(msg), amounts[index]);
	}
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(InventoryIdsPayloadTest, RejectsInvalidCountWithoutMutatingPacket) {
	NetworkMessage msg;
	InventoryIdsPayload::Writer writer(msg);
	const auto position = msg.getBufferPosition();
	const auto length = msg.getLength();

	EXPECT_EQ(writer.add(1000, 3, 0x40000000), InventoryIdsPayload::AddRecordResult::InvalidCount);
	EXPECT_EQ(msg.getBufferPosition(), position);
	EXPECT_EQ(msg.getLength(), length);
	EXPECT_EQ(writer.count(), 0);

	EXPECT_EQ(writer.add(1001, 4, 1), InventoryIdsPayload::AddRecordResult::Added);
	writer.finish();
	msg.addByte(0xA5);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), InventoryIdsPayload::OPCODE);
	ASSERT_EQ(msg.get<uint16_t>(), 1);
	EXPECT_EQ(msg.get<uint16_t>(), 1001);
	EXPECT_EQ(msg.getByte(), 4);
	EXPECT_EQ(readCompactCount(msg), 1);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(InventoryIdsPayloadTest, StopsAtCapacityWithoutLeavingPartialRecord) {
	NetworkMessage msg;
	InventoryIdsPayload::Writer writer(msg);

	while (true) {
		const auto position = msg.getBufferPosition();
		const auto length = msg.getLength();
		const auto result = writer.add(1000, 0, 1);
		if (result == InventoryIdsPayload::AddRecordResult::MessageFull) {
			EXPECT_EQ(msg.getBufferPosition(), position);
			EXPECT_EQ(msg.getLength(), length);
			break;
		}
		ASSERT_EQ(result, InventoryIdsPayload::AddRecordResult::Added);
	}

	ASSERT_GT(writer.count(), 10000);
	writer.finish();
	ASSERT_TRUE(msg.canAdd(1));
	msg.addByte(0xA5);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), InventoryIdsPayload::OPCODE);
	const auto recordCount = msg.get<uint16_t>();
	EXPECT_EQ(recordCount, writer.count());
	for (uint16_t index = 0; index < recordCount; ++index) {
		EXPECT_EQ(msg.get<uint16_t>(), 1000);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_EQ(readCompactCount(msg), 1);
	}
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}
