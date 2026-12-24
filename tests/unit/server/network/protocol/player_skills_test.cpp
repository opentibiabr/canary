#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/player_skills.hpp"

namespace {
	constexpr uint8_t boundarySentinel = 0xEF;

	void rewind(NetworkMessage &msg) {
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	}

	void expectBoundary(NetworkMessage &msg) {
		EXPECT_EQ(msg.getByte(), boundarySentinel);
		EXPECT_FALSE(msg.canRead(1));
	}
}

TEST(PlayerSkillsProtocolTest, WritesAnEmptyListWhenEveryBoostIsUnsupported) {
	const std::array boosts {
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_UNDEFINED, 9 },
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_FIRE, 0 },
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_EARTH, -4 },
	};
	NetworkMessage msg;
	PlayerSkillsProtocol::writeMagicSkillBoosts(msg, boosts);
	msg.addByte(boundarySentinel);

	rewind(msg);
	EXPECT_EQ(msg.getByte(), 0);
	expectBoundary(msg);
}

TEST(PlayerSkillsProtocolTest, WritesOneBoostAndClampsItsValueToU16) {
	const std::array boosts {
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_ENERGY, std::numeric_limits<int32_t>::max() },
	};
	NetworkMessage msg;
	PlayerSkillsProtocol::writeMagicSkillBoosts(msg, boosts);
	msg.addByte(boundarySentinel);

	rewind(msg);
	ASSERT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), CIPBIA_ELEMENTAL_ENERGY);
	EXPECT_EQ(msg.get<uint16_t>(), std::numeric_limits<uint16_t>::max());
	expectBoundary(msg);
}

TEST(PlayerSkillsProtocolTest, PreservesTheOrderOfMultipleSupportedBoosts) {
	const std::array boosts {
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_FIRE, 3 },
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_UNDEFINED, 99 },
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_ICE, 0 },
		PlayerSkillsProtocol::MagicSkillBoost { CIPBIA_ELEMENTAL_DEATH, 12 },
	};
	NetworkMessage msg;
	PlayerSkillsProtocol::writeMagicSkillBoosts(msg, boosts);
	msg.addByte(boundarySentinel);

	rewind(msg);
	ASSERT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.getByte(), CIPBIA_ELEMENTAL_FIRE);
	EXPECT_EQ(msg.get<uint16_t>(), 3);
	EXPECT_EQ(msg.getByte(), CIPBIA_ELEMENTAL_DEATH);
	EXPECT_EQ(msg.get<uint16_t>(), 12);
	expectBoundary(msg);
}

TEST(PlayerSkillsProtocolTest, WritesExactlyTheU8MaximumBoostCount) {
	std::vector<PlayerSkillsProtocol::MagicSkillBoost> boosts(std::numeric_limits<uint8_t>::max(), { CIPBIA_ELEMENTAL_HOLY, 7 });
	NetworkMessage msg;
	PlayerSkillsProtocol::writeMagicSkillBoosts(msg, boosts);
	msg.addByte(boundarySentinel);

	rewind(msg);
	ASSERT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	for (size_t index = 0; index < boosts.size(); ++index) {
		EXPECT_EQ(msg.getByte(), CIPBIA_ELEMENTAL_HOLY);
		EXPECT_EQ(msg.get<uint16_t>(), 7);
	}
	expectBoundary(msg);
}

TEST(PlayerSkillsProtocolTest, CapsA256EntryListWithoutCrossingItsBoundary) {
	std::vector<PlayerSkillsProtocol::MagicSkillBoost> boosts(256, { CIPBIA_ELEMENTAL_PHYSICAL, 1 });
	boosts.back() = { CIPBIA_ELEMENTAL_AGONY, 0x1234 };
	NetworkMessage msg;
	PlayerSkillsProtocol::writeMagicSkillBoosts(msg, boosts);
	msg.addByte(boundarySentinel);

	rewind(msg);
	ASSERT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	for (size_t index = 0; index < std::numeric_limits<uint8_t>::max(); ++index) {
		EXPECT_EQ(msg.getByte(), CIPBIA_ELEMENTAL_PHYSICAL);
		EXPECT_EQ(msg.get<uint16_t>(), 1);
	}
	expectBoundary(msg);
}
