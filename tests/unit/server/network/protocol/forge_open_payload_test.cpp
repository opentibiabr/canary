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

#include "server/network/protocol/forge_open_payload.hpp"

namespace {
	using TierGroups = std::vector<ForgeOpenPayload::ConvergenceFusionGroup>;

	struct DecodedPayload {
		uint8_t opcode = 0;
		TierGroups fusionGroups;
		TierGroups convergenceFusionGroups;
		std::vector<ForgeOpenPayload::TransferGroup> transferGroups;
		std::vector<ForgeOpenPayload::TransferGroup> convergenceTransferGroups;
		uint16_t dustLimit = 0;
	};

	TierGroups readTierGroups(NetworkMessage &msg) {
		TierGroups groups;
		const auto groupCount = msg.get<uint16_t>();
		groups.reserve(groupCount);
		for (uint16_t groupIndex = 0; groupIndex < groupCount; ++groupIndex) {
			auto &group = groups.emplace_back();
			const auto itemCount = msg.getByte();
			group.reserve(itemCount);
			for (uint16_t itemIndex = 0; itemIndex < itemCount; ++itemIndex) {
				group.push_back({ msg.get<uint16_t>(), msg.getByte(), msg.get<uint16_t>() });
			}
		}
		return groups;
	}

	std::vector<ForgeOpenPayload::TransferGroup> readTransferGroups(NetworkMessage &msg) {
		std::vector<ForgeOpenPayload::TransferGroup> groups;
		const auto groupCount = msg.getByte();
		groups.reserve(groupCount);
		for (uint16_t groupIndex = 0; groupIndex < groupCount; ++groupIndex) {
			auto &group = groups.emplace_back();
			const auto senderCount = msg.get<uint16_t>();
			group.senders.reserve(senderCount);
			for (uint32_t senderIndex = 0; senderIndex < senderCount; ++senderIndex) {
				group.senders.push_back({ msg.get<uint16_t>(), msg.getByte(), msg.get<uint16_t>() });
			}

			const auto receiverCount = msg.get<uint16_t>();
			group.receivers.reserve(receiverCount);
			for (uint32_t receiverIndex = 0; receiverIndex < receiverCount; ++receiverIndex) {
				group.receivers.push_back({ msg.get<uint16_t>(), msg.get<uint16_t>() });
			}
		}
		return groups;
	}

	DecodedPayload decode(NetworkMessage &msg, ForgeOpenPayload::DustLimitEncoding dustEncoding) {
		DecodedPayload payload;
		payload.opcode = msg.getByte();
		payload.fusionGroups = readTierGroups(msg);
		payload.convergenceFusionGroups = readTierGroups(msg);
		payload.transferGroups = readTransferGroups(msg);
		payload.convergenceTransferGroups = readTransferGroups(msg);
		payload.dustLimit = dustEncoding == ForgeOpenPayload::DustLimitEncoding::UpgradeCount ? msg.getByte() : msg.get<uint16_t>();
		return payload;
	}
}

TEST(ForgeOpenPayloadTest, WritesEmptyCurrentPacketAndPreservesTheNextOpcode) {
	ForgeOpenPayload::Payload payload;
	payload.dustLimit = ForgeOpenPayload::DustLimit::upgradeCount(9);

	NetworkMessage msg;
	ASSERT_TRUE(ForgeOpenPayload::write(msg, payload));
	const auto packetEnd = msg.getBufferPosition();
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	const auto decoded = decode(msg, ForgeOpenPayload::DustLimitEncoding::UpgradeCount);
	EXPECT_EQ(decoded.opcode, ForgeOpenPayload::OPCODE);
	EXPECT_TRUE(decoded.fusionGroups.empty());
	EXPECT_TRUE(decoded.convergenceFusionGroups.empty());
	EXPECT_TRUE(decoded.transferGroups.empty());
	EXPECT_TRUE(decoded.convergenceTransferGroups.empty());
	EXPECT_EQ(decoded.dustLimit, 9);
	EXPECT_EQ(msg.getBufferPosition(), packetEnd);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeOpenPayloadTest, WritesOneAndMultipleRecordsUsingTheExactGroupShapes) {
	ForgeOpenPayload::Payload payload;
	payload.fusionGroups.push_back({ ForgeOpenPayload::TierEntry { 0x1101, 1, 2 } });
	payload.fusionGroups.push_back({ ForgeOpenPayload::TierEntry { 0x1102, 2, 3 } });
	payload.convergenceFusionGroups.push_back({ { 0x2201, 3, 4 }, { 0x2202, 4, 5 } });
	payload.transferGroups.push_back({
		.senders = { { 0x3301, 2, 6 }, { 0x3301, 3, 7 } },
		.receivers = { { 0x3302, 8 }, { 0x3303, 9 } },
	});
	payload.convergenceTransferGroups.push_back({
		.senders = { { 0x4401, 4, 10 } },
		.receivers = { { 0x4402, 11 } },
	});
	payload.dustLimit = ForgeOpenPayload::DustLimit::upgradeCount(12);

	NetworkMessage msg;
	ASSERT_TRUE(ForgeOpenPayload::write(msg, payload));
	const auto packetEnd = msg.getBufferPosition();
	msg.addByte(0xEF);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	const auto decoded = decode(msg, ForgeOpenPayload::DustLimitEncoding::UpgradeCount);
	ASSERT_EQ(decoded.fusionGroups.size(), 2);
	ASSERT_EQ(decoded.fusionGroups[0].size(), 1);
	ASSERT_EQ(decoded.fusionGroups[1].size(), 1);
	EXPECT_EQ(decoded.fusionGroups[0].front(), payload.fusionGroups[0].front());
	EXPECT_EQ(decoded.fusionGroups[1].front(), payload.fusionGroups[1].front());
	ASSERT_EQ(decoded.convergenceFusionGroups.size(), 1);
	EXPECT_EQ(decoded.convergenceFusionGroups[0], payload.convergenceFusionGroups[0]);
	EXPECT_EQ(decoded.transferGroups, payload.transferGroups);
	EXPECT_EQ(decoded.convergenceTransferGroups, payload.convergenceTransferGroups);
	EXPECT_EQ(decoded.dustLimit, 12);
	EXPECT_EQ(msg.getBufferPosition(), packetEnd);
	EXPECT_EQ(msg.getByte(), 0xEF);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeOpenPayloadTest, CapsUint8CardinalityAndTransferGroupCountsWithoutWrapping) {
	ForgeOpenPayload::Payload payload;
	auto &fusionGroup = payload.convergenceFusionGroups.emplace_back();
	for (uint16_t index = 0; index < 256; ++index) {
		fusionGroup.push_back({ static_cast<uint16_t>(0x1000 + index), static_cast<uint8_t>(index), static_cast<uint16_t>(index + 1) });
	}
	for (uint16_t index = 0; index < 256; ++index) {
		payload.transferGroups.push_back({
			.senders = { { static_cast<uint16_t>(0x2000 + index), 2, 1 } },
		});
		payload.convergenceTransferGroups.push_back({
			.receivers = { { static_cast<uint16_t>(0x3000 + index), 1 } },
		});
	}
	payload.dustLimit = ForgeOpenPayload::DustLimit::upgradeCount(1);

	NetworkMessage msg;
	ASSERT_TRUE(ForgeOpenPayload::write(msg, payload));
	const auto packetEnd = msg.getBufferPosition();
	msg.addByte(0xF0);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	const auto decoded = decode(msg, ForgeOpenPayload::DustLimitEncoding::UpgradeCount);
	ASSERT_EQ(decoded.convergenceFusionGroups.size(), 1);
	EXPECT_EQ(decoded.convergenceFusionGroups[0].size(), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(decoded.convergenceFusionGroups[0].back(), fusionGroup[std::numeric_limits<uint8_t>::max() - 1]);
	EXPECT_EQ(decoded.transferGroups.size(), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(decoded.convergenceTransferGroups.size(), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(msg.getBufferPosition(), packetEnd);
	EXPECT_EQ(msg.getByte(), 0xF0);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeOpenPayloadTest, TruncatesLargeUint16ListsAtACompleteRecordBoundary) {
	ForgeOpenPayload::Payload payload;
	auto &group = payload.transferGroups.emplace_back();
	for (uint32_t index = 0; index < 20000; ++index) {
		group.senders.push_back({ static_cast<uint16_t>(index + 1), 2, 1 });
	}
	payload.dustLimit = ForgeOpenPayload::DustLimit::upgradeCount(2);

	NetworkMessage msg;
	ASSERT_TRUE(ForgeOpenPayload::write(msg, payload));
	const auto packetEnd = msg.getBufferPosition();
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	const auto decoded = decode(msg, ForgeOpenPayload::DustLimitEncoding::UpgradeCount);
	ASSERT_EQ(decoded.transferGroups.size(), 1);
	EXPECT_GT(decoded.transferGroups[0].senders.size(), 0);
	EXPECT_LT(decoded.transferGroups[0].senders.size(), group.senders.size());
	EXPECT_TRUE(decoded.transferGroups[0].receivers.empty());
	EXPECT_EQ(decoded.transferGroups[0].senders.back(), group.senders[decoded.transferGroups[0].senders.size() - 1]);
	EXPECT_EQ(msg.getBufferPosition(), packetEnd);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeOpenPayloadTest, PreservesTailAndNextOpcodeNearMessageCapacity) {
	constexpr size_t currentMinimumSize = ForgeOpenPayload::FIXED_FIELDS_SIZE + sizeof(uint8_t);
	constexpr size_t fusionGroupSize = ForgeOpenPayload::FUSION_GROUP_HEADER_SIZE + ForgeOpenPayload::TIER_ENTRY_SIZE;

	NetworkMessage msg;
	while (msg.canAdd(currentMinimumSize + 2 * fusionGroupSize)) {
		msg.addByte(0xCC);
	}
	ASSERT_TRUE(msg.canAdd(currentMinimumSize + fusionGroupSize + sizeof(uint8_t)));
	ASSERT_FALSE(msg.canAdd(currentMinimumSize + 2 * fusionGroupSize));
	const auto packetStart = msg.getBufferPosition();

	ForgeOpenPayload::Payload payload;
	payload.fusionGroups.push_back({ ForgeOpenPayload::TierEntry { 0x1111, 1, 2 } });
	payload.fusionGroups.push_back({ ForgeOpenPayload::TierEntry { 0x2222, 2, 3 } });
	payload.dustLimit = ForgeOpenPayload::DustLimit::upgradeCount(3);
	ASSERT_TRUE(ForgeOpenPayload::write(msg, payload));
	const auto packetEnd = msg.getBufferPosition();
	msg.addByte(0xF1);
	msg.setBufferPosition(packetStart);

	const auto decoded = decode(msg, ForgeOpenPayload::DustLimitEncoding::UpgradeCount);
	ASSERT_EQ(decoded.fusionGroups.size(), 1);
	EXPECT_EQ(decoded.fusionGroups[0].front(), payload.fusionGroups[0].front());
	EXPECT_EQ(decoded.dustLimit, 3);
	EXPECT_EQ(msg.getBufferPosition(), packetEnd);
	EXPECT_EQ(msg.getByte(), 0xF1);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeOpenPayloadTest, PreservesLegacyDustWidthAndSaturatesItsCapacity) {
	ForgeOpenPayload::Payload payload;
	payload.dustLimit = ForgeOpenPayload::DustLimit::legacyCapacity(std::numeric_limits<uint64_t>::max());

	NetworkMessage msg;
	ASSERT_TRUE(ForgeOpenPayload::write(msg, payload));
	const auto packetEnd = msg.getBufferPosition();
	msg.addByte(0xF2);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	const auto decoded = decode(msg, ForgeOpenPayload::DustLimitEncoding::LegacyCapacity);
	EXPECT_EQ(decoded.dustLimit, std::numeric_limits<uint16_t>::max());
	EXPECT_EQ(msg.getBufferPosition(), packetEnd);
	EXPECT_EQ(msg.getByte(), 0xF2);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeOpenPayloadTest, SaturatesAggregatedItemAmountsWithoutWrapping) {
	EXPECT_EQ(ForgeOpenPayload::saturatingAmount(0, 1), 1);
	EXPECT_EQ(ForgeOpenPayload::saturatingAmount(65000, 535), std::numeric_limits<uint16_t>::max());
	EXPECT_EQ(ForgeOpenPayload::saturatingAmount(65000, 536), std::numeric_limits<uint16_t>::max());
	EXPECT_EQ(ForgeOpenPayload::saturatingAmount(std::numeric_limits<uint16_t>::max(), 1), std::numeric_limits<uint16_t>::max());
}

TEST(ForgeOpenPayloadTest, RejectsMissingMinimumCapacityWithoutMutation) {
	constexpr size_t currentMinimumSize = ForgeOpenPayload::FIXED_FIELDS_SIZE + sizeof(uint8_t);
	NetworkMessage msg;
	while (msg.canAdd(currentMinimumSize)) {
		msg.addByte(0xCC);
	}
	const auto position = msg.getBufferPosition();
	const auto length = msg.getLength();

	EXPECT_FALSE(ForgeOpenPayload::write(msg, ForgeOpenPayload::Payload {}));
	EXPECT_EQ(msg.getBufferPosition(), position);
	EXPECT_EQ(msg.getLength(), length);
}
