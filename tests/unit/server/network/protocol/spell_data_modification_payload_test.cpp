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
#include "server/network/protocol/spell_data_modification_payload.hpp"

namespace {
	void rewind(NetworkMessage &msg) {
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	}
}

TEST(SpellDataModificationPayloadTest, WritesAllPropertiesAndPreservesThePacketBoundary) {
	const std::vector<SpellDataModification> modifications {
		{ 13, SpellDataModificationType::Mana, 120 },
		{ 24, SpellDataModificationType::CooldownMilliseconds, 1500 },
		{ 43, SpellDataModificationType::PrimaryGroupCooldownMilliseconds, 750 },
		{ 59, SpellDataModificationType::SecondaryGroupCooldownMilliseconds, 250 },
	};

	NetworkMessage msg;
	ASSERT_TRUE(SpellDataModificationPayload::write(msg, modifications));
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.getByte(), 0x60);
	ASSERT_EQ(msg.get<uint16_t>(), modifications.size());
	for (size_t index = 0; index < modifications.size(); ++index) {
		const auto &expected = modifications[index];
		EXPECT_EQ(msg.get<uint16_t>(), expected.spellId);
		EXPECT_EQ(msg.getByte(), index);
		EXPECT_EQ(msg.get<uint32_t>(), expected.value);
	}
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(SpellDataModificationPayloadTest, WritesAValidEmptyCollection) {
	NetworkMessage msg;
	ASSERT_TRUE(SpellDataModificationPayload::write(msg, {}));
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.getByte(), 0x60);
	EXPECT_EQ(msg.get<uint16_t>(), 0);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(SpellDataModificationPayloadTest, RejectsInvalidRecordsWithoutMutatingTheMessage) {
	for (const auto &invalid : {
			 SpellDataModification { 0, SpellDataModificationType::Mana, 1 },
			 SpellDataModification { 13, static_cast<SpellDataModificationType>(4), 1 },
		 }) {
		NetworkMessage msg;
		msg.addByte(0xEE);
		const auto position = msg.getBufferPosition();
		const auto length = msg.getLength();

		EXPECT_FALSE(SpellDataModificationPayload::write(msg, { invalid }));
		EXPECT_EQ(msg.getBufferPosition(), position);
		EXPECT_EQ(msg.getLength(), length);
	}
}

TEST(SpellDataModificationPayloadTest, RejectsTooManyRecordsWithoutMutatingTheMessage) {
	std::vector<SpellDataModification> modifications(
		static_cast<size_t>(std::numeric_limits<uint16_t>::max()) + 1,
		SpellDataModification { 13, SpellDataModificationType::Mana, 1 }
	);
	NetworkMessage msg;
	const auto position = msg.getBufferPosition();
	const auto length = msg.getLength();

	EXPECT_FALSE(SpellDataModificationPayload::write(msg, modifications));
	EXPECT_EQ(msg.getBufferPosition(), position);
	EXPECT_EQ(msg.getLength(), length);
}

TEST(SpellDataModificationPayloadTest, RejectsCapacityFailureWithoutLeavingAPartialPacket) {
	NetworkMessage msg;
	while (msg.canAdd(10)) {
		msg.addByte(0xEE);
	}
	const auto position = msg.getBufferPosition();
	const auto length = msg.getLength();

	EXPECT_FALSE(SpellDataModificationPayload::write(msg, { SpellDataModification { 13, SpellDataModificationType::Mana, 1 } }));
	EXPECT_EQ(msg.getBufferPosition(), position);
	EXPECT_EQ(msg.getLength(), length);
}

TEST(SpellDataModificationPayloadTest, ResetsRemovedKeysToTheCurrentBaseValue) {
	const SpellDataModificationCache previous {
		{ 0x0D01, CachedSpellDataModification { .effectiveValue = 80, .baseValue = 100 } },
	};
	const SpellDataModificationValues currentBaseValues {
		{ 0x0D01, 120 },
	};

	const auto values = SpellDataModificationPayload::buildSerializedValues(previous, {}, currentBaseValues);
	ASSERT_EQ(values.size(), 1);
	EXPECT_EQ(values.at(0x0D01), 120);
}

TEST(SpellDataModificationPayloadTest, RetainsTheCachedBaseWhenASpellLeavesTheRegistry) {
	const SpellDataModificationCache previous {
		{ 0x0D01, CachedSpellDataModification { .effectiveValue = 80, .baseValue = 100 } },
	};
	const SpellDataModificationCache current {
		{ 0x1801, CachedSpellDataModification { .effectiveValue = 60, .baseValue = 75 } },
	};

	const auto values = SpellDataModificationPayload::buildSerializedValues(previous, current, {});
	ASSERT_EQ(values.size(), 2);
	EXPECT_EQ(values.at(0x0D01), 100);
	EXPECT_EQ(values.at(0x1801), 60);
}
