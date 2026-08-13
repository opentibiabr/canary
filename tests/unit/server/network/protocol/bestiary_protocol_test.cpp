#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/bestiary_protocol.hpp"

namespace {
	void rewind(NetworkMessage &msg) {
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	}
}

TEST(BestiaryProtocolTest, WritesLockedModernMonsterSearchEntry) {
	NetworkMessage msg;
	BestiaryProtocol::addModernMonsterSearchEntry(msg, {
		.raceId = 22,
		.isNew = false,
		.progress = 0,
		.occurrence = 3,
		.animusBonus = 0,
	});
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.get<uint16_t>(), 22);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.get<uint16_t>(), 0);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(BestiaryProtocolTest, WritesNewProgressedModernEntry) {
	NetworkMessage msg;
	BestiaryProtocol::addModernMonsterSearchEntry(msg, {
		.raceId = 22,
		.isNew = true,
		.progress = 2,
		.occurrence = 1,
		.animusBonus = 125,
	});
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.get<uint16_t>(), 22);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.get<uint16_t>(), 125);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(BestiaryProtocolTest, WritesTrackerCompletionAsCanonicalBoolean) {
	const std::array entries = {
		BestiaryProtocol::MonsterTrackerEntry {
			.raceId = 22,
			.totalKills = 1000,
			.stageKills = { 10, 100, 1000 },
			.isComplete = true,
		},
		BestiaryProtocol::MonsterTrackerEntry {
			.raceId = 23,
			.totalKills = 99,
			.stageKills = { 10, 100, 1000 },
			.isComplete = false,
		},
	};

	NetworkMessage msg;
	BestiaryProtocol::writeMonsterTrackerEntries(msg, entries);
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.get<uint16_t>(), 22);
	EXPECT_EQ(msg.get<uint32_t>(), 1000);
	EXPECT_EQ(msg.get<uint16_t>(), 10);
	EXPECT_EQ(msg.get<uint16_t>(), 100);
	EXPECT_EQ(msg.get<uint16_t>(), 1000);
	EXPECT_EQ(msg.getByte(), 1);

	EXPECT_EQ(msg.get<uint16_t>(), 23);
	EXPECT_EQ(msg.get<uint32_t>(), 99);
	EXPECT_EQ(msg.get<uint16_t>(), 10);
	EXPECT_EQ(msg.get<uint16_t>(), 100);
	EXPECT_EQ(msg.get<uint16_t>(), 1000);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(BestiaryProtocolTest, CapsTrackerEntriesAtUint8Boundary) {
	std::vector<BestiaryProtocol::MonsterTrackerEntry> entries(std::numeric_limits<uint8_t>::max() + 1);
	for (size_t index = 0; index < entries.size(); ++index) {
		entries[index].raceId = static_cast<uint16_t>(index + 1);
	}

	NetworkMessage msg;
	BestiaryProtocol::writeMonsterTrackerEntries(msg, entries);
	rewind(msg);

	ASSERT_EQ(msg.getByte(), std::numeric_limits<uint8_t>::max());
	for (uint16_t index = 0; index < std::numeric_limits<uint8_t>::max(); ++index) {
		EXPECT_EQ(msg.get<uint16_t>(), index + 1);
		EXPECT_EQ(msg.get<uint32_t>(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.getByte(), 0);
	}
	EXPECT_FALSE(msg.canRead(1));
}
