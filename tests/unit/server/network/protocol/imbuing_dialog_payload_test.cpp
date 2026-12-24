#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/imbuing_dialog_payload.hpp"

namespace {
	void rewind(NetworkMessage &msg) {
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	}
}

TEST(ImbuingDialogPayloadTest, WritesAvailabilityAndLegacyCompatibilityAsCanonicalBooleans) {
	NetworkMessage msg;
	ImbuingDialogPayload::writeHeader(msg, 2, true);
	ImbuingDialogPayload::writeScrollState(msg, true);
	msg.add<uint16_t>(0);
	msg.add<uint32_t>(0);
	msg.addByte(0xFE);
	rewind(msg);

	EXPECT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), ImbuingDialogPayload::LEGACY_SCROLL_COMPATIBILITY_FLAG);
	EXPECT_EQ(msg.get<uint16_t>(), 0);
	EXPECT_EQ(msg.get<uint32_t>(), 0);
	EXPECT_EQ(msg.getByte(), 0xFE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ImbuingDialogPayloadTest, WritesUnavailableRuntimeStateWithoutChangingTheBoundary) {
	NetworkMessage msg;
	ImbuingDialogPayload::writeHeader(msg, 2, false);
	ImbuingDialogPayload::writeScrollState(msg, false);
	rewind(msg);

	EXPECT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), ImbuingDialogPayload::LEGACY_SCROLL_COMPATIBILITY_FLAG);
	EXPECT_FALSE(msg.canRead(1));
}
