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

#include "creatures/creatures_definitions.hpp"
#include "server/network/message/networkmessage.hpp"
#include "server/network/protocol/creature_icon_payload.hpp"

namespace {
	void rewind(NetworkMessage &msg) {
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	}
}

TEST(CreatureIconPayloadTest, WritesModernOtherIconValueVisibilityAndBoundary) {
	const std::vector<CreatureIcon> icons {
		CreatureIcon(CreatureIconModifications_t::Influenced, 4),
		CreatureIcon(CreatureIconModifications_t::Fiendish, 0),
	};
	NetworkMessage msg;
	CreatureIconPayload::writeOtherIcons(msg, icons, true);
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::Influenced));
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconCategory_t::Modifications));
	EXPECT_EQ(msg.get<uint16_t>(), 4);
	EXPECT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::Fiendish));
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconCategory_t::Modifications));
	EXPECT_EQ(msg.get<uint16_t>(), 0);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CreatureIconPayloadTest, PreservesLegacyOtherIconBoundary) {
	const std::vector<CreatureIcon> icons {
		CreatureIcon(CreatureIconModifications_t::Influenced, 4),
	};
	NetworkMessage msg;
	CreatureIconPayload::writeOtherIcons(msg, icons, false);
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.getByte(), 1);
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::Influenced));
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconCategory_t::Modifications));
	EXPECT_EQ(msg.get<uint16_t>(), 4);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CreatureIconPayloadTest, WritesUniqueCreatureIconValuesAndBoundary) {
	const std::vector<CreatureIcon> icons {
		CreatureIcon(CreatureIconQuests_t::RedCross),
		CreatureIcon(CreatureIconModifications_t::None),
		CreatureIcon(CreatureIconModifications_t::HigherDamageReceived),
		CreatureIcon(CreatureIconModifications_t::HigherDamageReceived, 2),
		CreatureIcon(CreatureIconModifications_t::WeeklyTaskMonster),
		CreatureIcon(CreatureIconModifications_t::BountyTaskMonster),
	};
	NetworkMessage msg;
	CreatureIconPayload::writeCreatureIcons(msg, icons);
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.getByte(), 3);
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::HigherDamageReceived));
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::WeeklyTaskMonster));
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::BountyTaskMonster));
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CreatureIconPayloadTest, WritesModernCreatureUpdateEnvelopesAndBoundaries) {
	constexpr uint32_t creatureId = 0x12345678;
	const std::vector<CreatureIcon> icons {
		CreatureIcon(CreatureIconModifications_t::Influenced, 4),
		CreatureIcon(CreatureIconModifications_t::WeeklyTaskMonster),
	};

	NetworkMessage otherIconsMsg;
	CreatureIconPayload::writeOtherIconsUpdate(otherIconsMsg, creatureId, icons, true);
	otherIconsMsg.addByte(0xA5);
	rewind(otherIconsMsg);

	EXPECT_EQ(otherIconsMsg.getByte(), CreatureIconPayload::CREATURE_UPDATE_OPCODE);
	EXPECT_EQ(otherIconsMsg.get<uint32_t>(), creatureId);
	EXPECT_EQ(otherIconsMsg.getByte(), CreatureIconPayload::OTHER_ICONS_UPDATE_TYPE);
	ASSERT_EQ(otherIconsMsg.getByte(), 2);
	EXPECT_EQ(otherIconsMsg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::Influenced));
	EXPECT_EQ(otherIconsMsg.getByte(), static_cast<uint8_t>(CreatureIconCategory_t::Modifications));
	EXPECT_EQ(otherIconsMsg.get<uint16_t>(), 4);
	EXPECT_EQ(otherIconsMsg.getByte(), 1);
	EXPECT_EQ(otherIconsMsg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::WeeklyTaskMonster));
	EXPECT_EQ(otherIconsMsg.getByte(), static_cast<uint8_t>(CreatureIconCategory_t::Modifications));
	EXPECT_EQ(otherIconsMsg.get<uint16_t>(), 0);
	EXPECT_EQ(otherIconsMsg.getByte(), 0);
	EXPECT_EQ(otherIconsMsg.getByte(), 0xA5);
	EXPECT_FALSE(otherIconsMsg.canRead(1));

	NetworkMessage creatureIconsMsg;
	CreatureIconPayload::writeCreatureIconsUpdate(creatureIconsMsg, creatureId, icons);
	creatureIconsMsg.addByte(0xA5);
	rewind(creatureIconsMsg);

	EXPECT_EQ(creatureIconsMsg.getByte(), CreatureIconPayload::CREATURE_UPDATE_OPCODE);
	EXPECT_EQ(creatureIconsMsg.get<uint32_t>(), creatureId);
	EXPECT_EQ(creatureIconsMsg.getByte(), CreatureIconPayload::CREATURE_ICONS_UPDATE_TYPE);
	ASSERT_EQ(creatureIconsMsg.getByte(), 2);
	EXPECT_EQ(creatureIconsMsg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::Influenced));
	EXPECT_EQ(creatureIconsMsg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::WeeklyTaskMonster));
	EXPECT_EQ(creatureIconsMsg.getByte(), 0xA5);
	EXPECT_FALSE(creatureIconsMsg.canRead(1));
}

TEST(CreatureIconPayloadTest, WritesEmptyCollectionsAndBoundary) {
	NetworkMessage msg;
	CreatureIconPayload::writeOtherIcons(msg, {}, true);
	CreatureIconPayload::writeCreatureIcons(msg, {});
	msg.addByte(0xA5);
	rewind(msg);

	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0);
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CreatureIconPayloadTest, PreservesModernFullCreatureCollectionBoundary) {
	const std::vector<CreatureIcon> icons {
		CreatureIcon(CreatureIconModifications_t::Influenced, 4),
		CreatureIcon(CreatureIconModifications_t::BountyTaskMonster),
	};
	NetworkMessage msg;
	CreatureIconPayload::writeOtherIcons(msg, icons, true);
	CreatureIconPayload::writeCreatureIcons(msg, icons);
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.getByte(), 2);
	for (size_t index = 0; index < 2; ++index) {
		(void)msg.getByte();
		(void)msg.getByte();
		(void)msg.get<uint16_t>();
		(void)msg.getByte();
	}
	ASSERT_EQ(msg.getByte(), 2);
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::Influenced));
	EXPECT_EQ(msg.getByte(), static_cast<uint8_t>(CreatureIconModifications_t::BountyTaskMonster));
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CreatureIconPayloadTest, CapsOtherIconsAtClientLimit) {
	const std::vector<CreatureIcon> icons {
		CreatureIcon(CreatureIconModifications_t::HigherDamageReceived),
		CreatureIcon(CreatureIconModifications_t::LowerDamageDealt),
		CreatureIcon(CreatureIconModifications_t::TurnedMelee),
		CreatureIcon(CreatureIconModifications_t::Influenced),
	};
	NetworkMessage msg;
	CreatureIconPayload::writeOtherIcons(msg, icons, true);
	msg.addByte(0xA5);
	rewind(msg);

	ASSERT_EQ(msg.getByte(), CreatureIconPayload::MAX_OTHER_ICONS);
	for (size_t index = 0; index < CreatureIconPayload::MAX_OTHER_ICONS; ++index) {
		(void)msg.getByte();
		(void)msg.getByte();
		(void)msg.get<uint16_t>();
		(void)msg.getByte();
	}
	EXPECT_EQ(msg.getByte(), 0xA5);
	EXPECT_FALSE(msg.canRead(1));
}
