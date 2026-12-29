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

#include "server/network/protocol/cyclopedia_map_payload.hpp"

namespace {
	std::optional<CyclopediaMapPayload::ActionRequest> parse(const std::vector<uint8_t> &body) {
		NetworkMessage msg;
		for (const auto byte : body) {
			msg.addByte(byte);
		}
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
		return CyclopediaMapPayload::readAction(msg);
	}

	std::vector<uint8_t> write(uint16_t areaId, bool isExploring, const std::vector<CyclopediaMapPayload::Viewpoint> &points) {
		NetworkMessage msg;
		CyclopediaMapPayload::writeDiscoveryArea(msg, areaId, isExploring, 5, points);
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
		std::vector<uint8_t> bytes;
		while (msg.getUnreadBytes() > 0) {
			bytes.push_back(msg.getByte(true));
		}
		return bytes;
	}
}

TEST(CyclopediaMapPayloadTest, AcceptsOnlyTheConfirmedClientBuild) {
	EXPECT_TRUE(CyclopediaMapPayload::isConfirmedClientBuild("15.32.fc91008af7516fbc4283ac22be09fdc29966ff12"));
	EXPECT_FALSE(CyclopediaMapPayload::isConfirmedClientBuild("15.25.0a00a0d67311e057aa8e659a84cdf51db9c08c03"));
	EXPECT_FALSE(CyclopediaMapPayload::isConfirmedClientBuild("15.32"));
	EXPECT_FALSE(CyclopediaMapPayload::isConfirmedClientBuild(""));
}

TEST(CyclopediaMapPayloadTest, ReadsEveryActionOfTheClient) {
	const auto reset = parse({ 0x00, 0x70, 0x00 });
	ASSERT_TRUE(reset);
	EXPECT_EQ(reset->action, CyclopediaMapPayload::Action::ResetViewpoints);
	EXPECT_EQ(reset->areaId, 112);

	const auto donation = parse({ 0x01, 0x18, 0x00, 0x40, 0x42, 0x0F, 0x00 });
	ASSERT_TRUE(donation);
	EXPECT_EQ(donation->action, CyclopediaMapPayload::Action::DonateArea);
	EXPECT_EQ(donation->areaId, 24);
	EXPECT_EQ(donation->amount, 1000000u);

	const auto progress = parse({ 0x02, 0x12, 0x02 });
	ASSERT_TRUE(progress);
	EXPECT_EQ(progress->action, CyclopediaMapPayload::Action::RetrieveSubareaProgress);
	EXPECT_EQ(progress->areaId, 530);
}

TEST(CyclopediaMapPayloadTest, RejectsIncompleteTrailingAndUnknownActions) {
	EXPECT_FALSE(parse({}));
	EXPECT_FALSE(parse({ 0x00 }));
	EXPECT_FALSE(parse({ 0x02, 0x12 }));
	EXPECT_FALSE(parse({ 0x02, 0x12, 0x02, 0x00 }));
	EXPECT_FALSE(parse({ 0x01, 0x18, 0x00 }));
	EXPECT_FALSE(parse({ 0x01, 0x18, 0x00, 0x40, 0x42, 0x0F }));
	EXPECT_FALSE(parse({ 0x03, 0x12, 0x02 }));
}

TEST(CyclopediaMapPayloadTest, WritesTheExploringFlagBeforeTheCounts) {
	EXPECT_EQ(write(530, false, {}), (std::vector<uint8_t> { 0xDD, 0x05, 0x12, 0x02, 0x00, 0x05, 0x00 }));
	EXPECT_EQ(
		write(112, true, { { Position(0x7E5D, 0x794D, 7), false }, { Position(0x7E60, 0x7950, 7), true } }),
		(std::vector<uint8_t> { 0xDD, 0x05, 0x70, 0x00, 0x01, 0x05, 0x02, 0x5D, 0x7E, 0x4D, 0x79, 0x07, 0x00, 0x60, 0x7E, 0x50, 0x79, 0x07, 0x01 })
	);
}
