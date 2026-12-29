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

#include "server/network/protocol/sound_trigger.hpp"

TEST(SoundTriggerProtocolTest, WritesStopMusicTemplateSentinelBeforeNextPacket) {
	NetworkMessage msg;
	SoundTriggerProtocol::write(
		msg,
		SoundTriggerProtocol::Type::MUSIC_TEMPLATE,
		SoundTriggerProtocol::STOP_MUSIC_TEMPLATE_ID
	);
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_EQ(msg.getByte(), 0x85);
	EXPECT_EQ(msg.getByte(), 0x01);
	EXPECT_EQ(msg.get<uint16_t>(), 0);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}
