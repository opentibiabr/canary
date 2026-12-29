#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/message_dialog_payload.hpp"

TEST(MessageDialogPayloadTest, PreservesOfficialDialogTypeValues) {
	EXPECT_EQ(0, static_cast<uint8_t>(ShowMessageDialogType::ImbuementSuccess));
	EXPECT_EQ(1, static_cast<uint8_t>(ShowMessageDialogType::ImbuementError));
	EXPECT_EQ(2, static_cast<uint8_t>(ShowMessageDialogType::ImbuementChanceFailed));
	EXPECT_EQ(3, static_cast<uint8_t>(ShowMessageDialogType::ImbuementStationGone));
	EXPECT_EQ(10, static_cast<uint8_t>(ShowMessageDialogType::ClearingSuccess));
	EXPECT_EQ(11, static_cast<uint8_t>(ShowMessageDialogType::ClearingError));
	EXPECT_EQ(20, static_cast<uint8_t>(ShowMessageDialogType::PreyMessage));
	EXPECT_EQ(21, static_cast<uint8_t>(ShowMessageDialogType::PreyError));
	EXPECT_EQ(30, static_cast<uint8_t>(ShowMessageDialogType::RetrieveError));
	EXPECT_EQ(40, static_cast<uint8_t>(ShowMessageDialogType::DailyRewardsDisabled));
	EXPECT_EQ(50, static_cast<uint8_t>(ShowMessageDialogType::ExaltationError));
	EXPECT_EQ(60, static_cast<uint8_t>(ShowMessageDialogType::BosstiaryPodiumReceived));
	EXPECT_EQ(70, static_cast<uint8_t>(ShowMessageDialogType::CapacityWarning));
	EXPECT_EQ(80, static_cast<uint8_t>(ShowMessageDialogType::ShowSpellbook));
	EXPECT_EQ(90, static_cast<uint8_t>(ShowMessageDialogType::NaggingMessage));
}

TEST(MessageDialogPayloadTest, WritesTypedDialogWithoutCrossingPacketBoundary) {
	NetworkMessage msg;
	MessageDialogPayload::write(msg, ShowMessageDialogType::PreyError, "Not enough prey cards.");
	msg.addByte(0xA5);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(MessageDialogPayload::OPCODE, msg.getByte());
	EXPECT_EQ(static_cast<uint8_t>(ShowMessageDialogType::PreyError), msg.getByte());
	EXPECT_EQ("Not enough prey cards.", msg.getString());
	EXPECT_EQ(0xA5, msg.getByte());
	EXPECT_FALSE(msg.canRead(1));
}
