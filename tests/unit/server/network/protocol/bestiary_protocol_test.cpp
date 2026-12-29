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
														   .difficulty = 4,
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
														   .difficulty = 4,
														   .occurrence = 1,
														   .animusBonus = 125,
													   });
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.get<uint16_t>(), 22);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.getByte(), 4);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.get<uint16_t>(), 125);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(BestiaryProtocolTest, WritesEmptyModernCharmMonsterListWithoutShiftingBoundary) {
	NetworkMessage msg;
	ASSERT_TRUE(BestiaryProtocol::writeModernCharmMonsterEntries(msg, {}));
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.get<uint16_t>(), 0);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(BestiaryProtocolTest, WritesSingleModernCharmMonsterWithoutAssignment) {
	const std::array entries = {
		BestiaryProtocol::CharmMonsterEntry {
			.raceId = 0x1234,
			.isFullyUnlocked = false,
		},
	};
	NetworkMessage msg;
	ASSERT_TRUE(BestiaryProtocol::writeModernCharmMonsterEntries(msg, entries));
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.get<uint16_t>(), 1);
	EXPECT_EQ(msg.get<uint16_t>(), 0x1234);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(BestiaryProtocolTest, WritesMultipleModernCharmMonstersWithOptionalAssignment) {
	const std::array entries = {
		BestiaryProtocol::CharmMonsterEntry {
			.raceId = 0x1234,
			.isFullyUnlocked = true,
			.assignedCharmId = uint8_t { 0 },
		},
		BestiaryProtocol::CharmMonsterEntry {
			.raceId = 0x5678,
			.isFullyUnlocked = false,
		},
	};
	NetworkMessage msg;
	ASSERT_TRUE(BestiaryProtocol::writeModernCharmMonsterEntries(msg, entries));
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.get<uint16_t>(), 2);
	EXPECT_EQ(msg.get<uint16_t>(), 0x1234);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.get<uint16_t>(), 0x5678);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0);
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

TEST(BestiaryProtocolTest, ReadsConditionalCharmActions) {
	struct TestCase {
		std::vector<uint8_t> bytes;
		BestiaryProtocol::CharmActionPayload expected;
	};
	const std::array testCases = {
		TestCase { { 0, 7 }, { .action = 0, .charmId = 7, .raceId = 0 } },
		TestCase { { 1, 8, 0x34, 0x12 }, { .action = 1, .charmId = 8, .raceId = 0x1234 } },
		TestCase { { 2, 9 }, { .action = 2, .charmId = 9, .raceId = 0 } },
		TestCase { { 3 }, { .action = 3, .charmId = 0, .raceId = 0 } },
	};

	for (const auto &testCase : testCases) {
		NetworkMessage msg;
		for (const auto byte : testCase.bytes) {
			msg.addByte(byte);
		}
		rewind(msg);

		const auto payload = BestiaryProtocol::readCharmAction(msg);
		ASSERT_TRUE(payload);
		EXPECT_EQ(payload->action, testCase.expected.action);
		EXPECT_EQ(payload->charmId, testCase.expected.charmId);
		EXPECT_EQ(payload->raceId, testCase.expected.raceId);
		EXPECT_FALSE(msg.canRead(1));
	}
}

TEST(BestiaryProtocolTest, RejectsMalformedCharmActionsWithoutMovingCursor) {
	const std::array malformedPackets = {
		std::vector<uint8_t> {},
		std::vector<uint8_t> { 0 },
		std::vector<uint8_t> { 1, 8, 0x34 },
		std::vector<uint8_t> { 3, 0 },
		std::vector<uint8_t> { 4 },
	};

	for (const auto &bytes : malformedPackets) {
		NetworkMessage msg;
		for (const auto byte : bytes) {
			msg.addByte(byte);
		}
		rewind(msg);
		const auto initialPosition = msg.getBufferPosition();

		EXPECT_FALSE(BestiaryProtocol::readCharmAction(msg));
		EXPECT_EQ(msg.getBufferPosition(), initialPosition);
	}
}

TEST(BestiaryProtocolTest, ReadsFixedCharmActionLayoutOfOtclient) {
	for (const uint8_t action : { 0, 1, 2, 3 }) {
		NetworkMessage msg;
		msg.addByte(action);
		msg.addByte(7);
		msg.add<uint16_t>(0x1234);
		rewind(msg);

		const auto payload = BestiaryProtocol::readCharmAction(msg, true);
		ASSERT_TRUE(payload);
		EXPECT_EQ(payload->action, action);
		EXPECT_EQ(payload->charmId, 7);
		EXPECT_EQ(payload->raceId, 0x1234);
		EXPECT_FALSE(msg.canRead(1));
	}

	const std::array malformedPackets = {
		std::vector<uint8_t> { 0, 7 },
		std::vector<uint8_t> { 4, 7, 0, 0 },
		std::vector<uint8_t> { 1, 7, 0, 0, 0 },
	};
	for (const auto &bytes : malformedPackets) {
		NetworkMessage msg;
		for (const auto byte : bytes) {
			msg.addByte(byte);
		}
		rewind(msg);
		const auto initialPosition = msg.getBufferPosition();

		EXPECT_FALSE(BestiaryProtocol::readCharmAction(msg, true));
		EXPECT_EQ(msg.getBufferPosition(), initialPosition);
	}
}

TEST(BestiaryProtocolTest, SaturatesAvailableCharmSlotsWithoutUnderflow) {
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(false, false, 0), 2);
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(false, false, 1), 1);
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(false, false, 2), 0);
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(false, false, 3), 0);

	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(true, false, 0), 6);
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(true, false, 5), 1);
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(true, false, 6), 0);
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(true, false, 7), 0);
}

TEST(BestiaryProtocolTest, PreservesExpandedPremiumCharmSlotSentinel) {
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(true, true, 0), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(true, true, 12), std::numeric_limits<uint8_t>::max());
	EXPECT_EQ(BestiaryProtocol::getAvailableCharmSlots(false, true, 1), 1);
}

TEST(BestiaryProtocolTest, ClassifiesNonHostileMonstersAsNonAttackers) {
	const auto profile = BestiaryProtocol::getMonsterAttackProfile(false, 4, true);

	EXPECT_EQ(profile.type, BestiaryProtocol::MonsterAttackType::None);
	EXPECT_FALSE(profile.isSpellcaster);
}

TEST(BestiaryProtocolTest, ClassifiesHostileMeleeSpellcasters) {
	const auto profile = BestiaryProtocol::getMonsterAttackProfile(true, 1, true);

	EXPECT_EQ(profile.type, BestiaryProtocol::MonsterAttackType::Melee);
	EXPECT_TRUE(profile.isSpellcaster);
}

TEST(BestiaryProtocolTest, ClassifiesHostileRangedNonSpellcasters) {
	const auto profile = BestiaryProtocol::getMonsterAttackProfile(true, 4, false);

	EXPECT_EQ(profile.type, BestiaryProtocol::MonsterAttackType::Ranged);
	EXPECT_FALSE(profile.isSpellcaster);
}
TEST(BestiaryProtocolTest, UsesCanonicalBosstiaryUnlockGradeValues) {
	EXPECT_EQ(static_cast<uint8_t>(BestiaryProtocol::BossUnlockGrade::None), 0);
	EXPECT_EQ(static_cast<uint8_t>(BestiaryProtocol::BossUnlockGrade::Prowess), 1);
	EXPECT_EQ(static_cast<uint8_t>(BestiaryProtocol::BossUnlockGrade::Expertise), 2);
	EXPECT_EQ(static_cast<uint8_t>(BestiaryProtocol::BossUnlockGrade::Mastery), 3);
}

TEST(BestiaryProtocolTest, RejectsInvalidBosstiaryUnlockGradeWithoutPartialPayload) {
	NetworkMessage msg;
	const auto position = msg.getBufferPosition();
	const auto length = msg.getLength();

	EXPECT_FALSE(BestiaryProtocol::writeBosstiarySlotData(msg, {
																   .unlockGrade = static_cast<BestiaryProtocol::BossUnlockGrade>(4),
															   }));
	EXPECT_EQ(msg.getBufferPosition(), position);
	EXPECT_EQ(msg.getLength(), length);
}

TEST(BestiaryProtocolTest, WritesBosstiarySlotDataAndSuppressesInactiveRemovalPrice) {
	NetworkMessage msg;
	const BestiaryProtocol::BosstiarySlotData slot {
		.rarity = 3,
		.killCount = 0x11223344,
		.lootBonus = 0x5566,
		.killBonus = 7,
		.unlockGrade = BestiaryProtocol::BossUnlockGrade::Expertise,
		.removePrice = 0x99AABBCC,
		.inactive = true,
	};
	ASSERT_TRUE(BestiaryProtocol::writeBosstiarySlotData(msg, slot));
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.getByte(), 3);
	EXPECT_EQ(msg.get<uint32_t>(), 0x11223344);
	EXPECT_EQ(msg.get<uint16_t>(), 0x5566);
	EXPECT_EQ(msg.getByte(), 7);
	EXPECT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.get<uint32_t>(), 0);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(BestiaryProtocolTest, RejectsBosstiarySlotCapacityFailureWithoutPartialPayload) {
	NetworkMessage msg;
	constexpr size_t payloadSize = sizeof(uint8_t) + sizeof(uint32_t) + sizeof(uint16_t) + sizeof(uint8_t) + sizeof(uint8_t) + sizeof(uint32_t) + sizeof(uint8_t);
	while (msg.canAdd(payloadSize)) {
		msg.addByte(0xEE);
	}
	const auto position = msg.getBufferPosition();
	const auto length = msg.getLength();

	EXPECT_FALSE(BestiaryProtocol::writeBosstiarySlotData(msg, { .rarity = 1 }));
	EXPECT_EQ(msg.getBufferPosition(), position);
	EXPECT_EQ(msg.getLength(), length);
}
