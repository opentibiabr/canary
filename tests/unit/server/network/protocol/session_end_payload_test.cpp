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
#include "server/network/protocol/session_end_payload.hpp"

TEST(SessionEndProtocolTest, KeepsPublishedReasonValuesStable) {
	EXPECT_EQ(static_cast<uint8_t>(SESSION_END_CONFIRM_QUIT_GAME), 0);
	EXPECT_EQ(static_cast<uint8_t>(SESSION_END_OFFLINE_TRAINING), 1);
	EXPECT_EQ(static_cast<uint8_t>(SESSION_END_TAKEOVER), 2);
	EXPECT_EQ(static_cast<uint8_t>(SESSION_END_CHARACTER_DEAD_TIMEOUT), 3);
	EXPECT_EQ(static_cast<uint8_t>(SESSION_END_CHARACTER_TRADE), 4);
	EXPECT_EQ(static_cast<uint8_t>(SESSION_END_OTHER), 99);
	EXPECT_EQ(static_cast<uint8_t>(SESSION_END_REJECT_QUIT_GAME), 100);
}

TEST(SessionEndProtocolTest, WritesTypedReasonBeforeNextPacket) {
	NetworkMessage msg;
	SessionEndProtocol::write(msg, SESSION_END_OFFLINE_TRAINING);
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 0x18);
	EXPECT_EQ(msg.getByte(), 0x01);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}
