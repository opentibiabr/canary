#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/game_news.hpp"

TEST(GameNewsProtocolTest, WritesLocalNewsCheckTriggerWithoutCrossingBoundary) {
	NetworkMessage msg;
	GameNewsProtocol::writeCheckLocalNews(msg);
	msg.addByte(0xA5);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(GameNewsProtocol::SHOW_OPCODE, msg.getByte());
	EXPECT_EQ(GameNewsProtocol::CHECK_LOCAL_NEWS_ENTRY_ID, msg.get<uint32_t>());
	EXPECT_EQ(1, msg.getByte());
	EXPECT_EQ(0xA5, msg.getByte());
	EXPECT_FALSE(msg.canRead(1));
}
