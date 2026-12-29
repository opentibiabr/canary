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

#include "server/network/protocol/cyclopedia_combat_stats_payload.hpp"

namespace {
	void writeEmptyOffencePage(NetworkMessage &msg, std::optional<double> chanceEventBonus = std::nullopt) {
		msg.addByte(0xDA);
		msg.addByte(CyclopediaCombatStatsProtocol::OFFENCE_PAGE);
		msg.addByte(0);
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Critical { .eventBonus = chanceEventBonus });
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Critical {});
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Leech {});
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Leech {});
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Onslaught {});
		msg.addDouble(0); // Cleave.
		for (uint8_t range = 0; range < 7; ++range) {
			msg.add<uint16_t>(0); // Perfect shot.
		}
		for (uint8_t field = 0; field < 3; ++field) {
			msg.add<uint16_t>(0); // Flat damage and healing.
		}

		msg.add<uint16_t>(0); // Attack total.
		msg.add<uint16_t>(0); // Flat bonus.
		msg.add<uint16_t>(0); // Weapon attack.
		msg.addByte(0); // Skill id.
		msg.add<uint16_t>(0); // Attack skill.
		msg.add<uint16_t>(0); // Attack modifier.
		msg.addByte(0); // Base element.
		msg.addDouble(0); // Converted damage.
		msg.addByte(0); // Converted element.
		msg.addByte(0); // Distance accuracy count.

		msg.addDouble(0); // Powerful-foe damage.
		msg.add<uint16_t>(0); // Bestiary damage count.
		msg.addByte(0); // Has elemental critical chance.
		msg.addDouble(0); // Offensive-rune critical chance.
		msg.addDouble(0); // Auto-attack critical chance.
		msg.addByte(0); // Has elemental critical damage.
		msg.addDouble(0); // Offensive-rune critical damage.
		msg.addDouble(0); // Auto-attack critical damage.
		for (uint8_t field = 0; field < 4; ++field) {
			msg.add<uint16_t>(0); // Life/mana gain on hit/kill.
		}
		msg.addByte(0); // Has auto-attack skill.
		msg.addByte(0); // Has spell-damage skill.
		msg.addByte(0); // Has spell-healing skill.
		msg.addDouble(0); // Full-hit-points extra damage.
		msg.addDouble(0); // Low-hit-points extra damage.
		msg.addDouble(0); // Armor penetration.
		msg.addByte(0); // Elemental pierce count.
	}

	void consumeEmptyOffencePage(NetworkMessage &msg, uint8_t sourceValues = 26) {
		EXPECT_EQ(msg.getByte(), 0xDA);
		EXPECT_EQ(msg.getByte(), CyclopediaCombatStatsProtocol::OFFENCE_PAGE);
		EXPECT_EQ(msg.getByte(), 0);
		for (uint8_t field = 0; field < sourceValues; ++field) {
			EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		}
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		for (uint8_t field = 0; field < 10; ++field) {
			EXPECT_EQ(msg.get<uint16_t>(), 0);
		}
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		for (uint8_t field = 0; field < 4; ++field) {
			EXPECT_EQ(msg.get<uint16_t>(), 0);
		}
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		EXPECT_EQ(msg.getByte(), 0);
	}

	void writeEmptyDefencePage(NetworkMessage &msg) {
		msg.addByte(0xDA);
		msg.addByte(CyclopediaCombatStatsProtocol::DEFENCE_PAGE);
		msg.addByte(0);
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Dodge {});
		msg.add<uint32_t>(0); // Magic-shield total.
		msg.add<uint16_t>(0); // Magic-shield direct bonus.
		msg.addDouble(0); // Magic-shield percent bonus.
		msg.add<uint16_t>(0); // Physical reflection.
		msg.add<uint16_t>(0); // Armor.
		msg.add<uint16_t>(0); // Mantra.
		msg.add<uint16_t>(0); // Defence total.
		msg.add<uint16_t>(0); // Defence equipment.
		msg.addByte(0); // Defence skill id.
		msg.add<uint16_t>(0); // Defence skill.
		msg.add<uint16_t>(0); // Defence wheel.
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Mitigation {});
		msg.addByte(0); // Damage-reduction count.
	}

	void consumeEmptyDefencePage(NetworkMessage &msg) {
		EXPECT_EQ(msg.getByte(), 0xDA);
		EXPECT_EQ(msg.getByte(), CyclopediaCombatStatsProtocol::DEFENCE_PAGE);
		EXPECT_EQ(msg.getByte(), 0);
		for (uint8_t field = 0; field < 5; ++field) {
			EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		}
		EXPECT_EQ(msg.get<uint32_t>(), 0U);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		for (uint8_t field = 0; field < 5; ++field) {
			EXPECT_EQ(msg.get<uint16_t>(), 0);
		}
		EXPECT_EQ(msg.getByte(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		EXPECT_EQ(msg.get<uint16_t>(), 0);
		for (uint8_t field = 0; field < 5; ++field) {
			EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		}
		EXPECT_EQ(msg.getByte(), 0);
	}

	void writeEmptyMiscPage(NetworkMessage &msg) {
		msg.addByte(0xDA);
		msg.addByte(CyclopediaCombatStatsProtocol::MISC_PAGE);
		msg.addByte(0);
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Momentum {});
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Transcendence {});
		CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Amplification {});
		msg.addByte(0); // Current blessings.
		msg.addByte(0); // Maximum blessings.
		msg.addByte(0); // Active consumable-effect count.
		msg.addByte(0); // Consumable-cooldown count.
		msg.addByte(0); // Weapon-proficiency augment count.
		msg.addByte(0); // Wheel augment count.
		msg.addByte(0); // Equipment augment count.
	}

	void consumeEmptyMiscPage(NetworkMessage &msg) {
		EXPECT_EQ(msg.getByte(), 0xDA);
		EXPECT_EQ(msg.getByte(), CyclopediaCombatStatsProtocol::MISC_PAGE);
		EXPECT_EQ(msg.getByte(), 0);
		for (uint8_t field = 0; field < 12; ++field) {
			EXPECT_DOUBLE_EQ(msg.getDouble(), 0);
		}
		for (uint8_t field = 0; field < 7; ++field) {
			EXPECT_EQ(msg.getByte(), 0);
		}
	}
}

TEST(CyclopediaCombatStatsProtocolTest, GatesLegacyCombinedAndCurrentSplitPages) {
	EXPECT_FALSE(CyclopediaCombatStatsProtocol::canDispatchPage(CyclopediaCombatStatsProtocol::LEGACY_COMBINED_PAGE, false));
	EXPECT_FALSE(CyclopediaCombatStatsProtocol::canDispatchPage(CyclopediaCombatStatsProtocol::LEGACY_COMBINED_PAGE, true));
	for (const uint8_t page : {
			 CyclopediaCombatStatsProtocol::OFFENCE_PAGE,
			 CyclopediaCombatStatsProtocol::DEFENCE_PAGE,
			 CyclopediaCombatStatsProtocol::MISC_PAGE,
		 }) {
		EXPECT_FALSE(CyclopediaCombatStatsProtocol::canDispatchPage(page, false));
		EXPECT_TRUE(CyclopediaCombatStatsProtocol::canDispatchPage(page, true));
	}
	EXPECT_TRUE(CyclopediaCombatStatsProtocol::canDispatchPage(0x01, false));
	EXPECT_TRUE(CyclopediaCombatStatsProtocol::canDispatchPage(0x01, true));
}

TEST(CyclopediaCombatStatsProtocolTest, WritesEveryGroupInTheExact1530SourceOrder) {
	NetworkMessage msg;
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Critical { 1, 2, 3, 4, 5, 6 });
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Leech { 7, 8, 9, 10, 11 });
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Onslaught { 12, 13, 14, 15 });
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Dodge { 16, 17, 18, 19, 20 });
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Mitigation { 21, 22, 23, 24, 25 });
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Momentum { 26, 27, 28, 29, 30 });
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Transcendence { .total = 31, .equipment = 32, .amplification = 33, .eventBonus = 34 });
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Amplification { 35, 36, 37 });
	msg.addByte(0xEE);

	constexpr std::array<double, 37> expected = {
		1,
		2,
		3,
		4,
		5,
		6,
		7,
		8,
		9,
		10,
		11,
		12,
		13,
		14,
		15,
		16,
		17,
		18,
		19,
		20,
		21,
		22,
		23,
		24,
		25,
		26,
		27,
		28,
		29,
		30,
		31,
		32,
		33,
		34,
		35,
		36,
		37,
	};
	EXPECT_EQ(msg.getLength(), expected.size() * 5 + 1);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	for (const double value : expected) {
		EXPECT_DOUBLE_EQ(msg.getDouble(), value);
	}
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaCombatStatsProtocolTest, WritesTheCriticalChanceEventBonusAfterTheConcoctionValue) {
	NetworkMessage msg;
	CyclopediaCombatStatsProtocol::write(msg, CyclopediaCombatStatsProtocol::Critical { 1, 2, 3, 4, 5, 6, 7.0 });
	msg.addByte(0xEE);

	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	for (int value = 1; value <= 7; ++value) {
		EXPECT_DOUBLE_EQ(msg.getDouble(), value);
	}
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaCombatStatsProtocolTest, KeepsTheOfficialOffencePageAtTheNextPacketBoundary) {
	NetworkMessage msg;
	writeEmptyOffencePage(msg, 0.0);
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	consumeEmptyOffencePage(msg, 27);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(CyclopediaCombatStatsProtocolTest, KeepsCompleteSplitPagesAtTheNextPacketBoundary) {
	NetworkMessage msg;
	writeEmptyOffencePage(msg);
	writeEmptyDefencePage(msg);
	writeEmptyMiscPage(msg);
	msg.addByte(0xEE);
	msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);

	consumeEmptyOffencePage(msg);
	ASSERT_TRUE(msg.canRead(1));
	EXPECT_EQ(msg.getBuffer()[msg.getBufferPosition()], 0xDA);
	consumeEmptyDefencePage(msg);
	ASSERT_TRUE(msg.canRead(1));
	EXPECT_EQ(msg.getBuffer()[msg.getBufferPosition()], 0xDA);
	consumeEmptyMiscPage(msg);
	EXPECT_EQ(msg.getByte(), 0xEE);
	EXPECT_FALSE(msg.canRead(1));
}
