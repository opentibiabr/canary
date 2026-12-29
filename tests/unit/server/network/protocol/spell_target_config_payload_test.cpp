#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/spell_target_config_payload.hpp"

TEST(SpellTargetConfigPayloadTest, ReadsEmptyAndMultipleUpdates) {
	NetworkMessage empty;
	empty.addByte(0);
	empty.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	const auto emptyEntries = SpellTargetConfigPayload::read(empty);
	ASSERT_TRUE(emptyEntries);
	EXPECT_TRUE(emptyEntries->empty());

	NetworkMessage updates;
	updates.addByte(3);
	updates.add<uint16_t>(43);
	updates.addByte(1);
	updates.add<uint16_t>(59);
	updates.addByte(0);
	updates.add<uint16_t>(120);
	updates.addByte(0x7A);
	updates.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	const auto entries = SpellTargetConfigPayload::read(updates);
	ASSERT_TRUE(entries);
	ASSERT_EQ(3, entries->size());
	EXPECT_EQ(43, entries->at(0).spellId);
	EXPECT_TRUE(entries->at(0).enabled);
	EXPECT_EQ(59, entries->at(1).spellId);
	EXPECT_FALSE(entries->at(1).enabled);
	EXPECT_EQ(120, entries->at(2).spellId);
	EXPECT_TRUE(entries->at(2).enabled);
	EXPECT_FALSE(updates.canRead(1));
}

TEST(SpellTargetConfigPayloadTest, RejectsTruncatedListsBeforeApplyingAnyEntry) {
	NetworkMessage truncated;
	truncated.addByte(2);
	truncated.add<uint16_t>(43);
	truncated.addByte(1);
	truncated.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	EXPECT_FALSE(SpellTargetConfigPayload::read(truncated));
	EXPECT_EQ(NetworkMessage::INITIAL_BUFFER_POSITION + 1, truncated.getBufferPosition());
}
