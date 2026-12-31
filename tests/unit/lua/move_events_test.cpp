/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#ifndef USE_PRECOMPILED_HEADERS
	#include <utility>
#endif

#include <gtest/gtest.h>

#include "items/item.hpp"
#include "items/items.hpp"
#include "lua/creature/movement.hpp"

namespace {
	constexpr uint16_t ringId = 40;
	constexpr uint16_t otherRingId = 41;
	constexpr uint16_t ringUniqueId = 5000;

	/// What a reload does with the movement events of items.xml and with the ones of the scripts.
	class MoveEventsTest : public testing::Test {
	protected:
		void SetUp() override {
			auto &items = Item::items.getItems();
			m_originalSize = items.size();
			if (items.size() <= otherRingId) {
				items.resize(otherRingId + 1);
			}
			m_originalRing = std::exchange(items[ringId], ItemType {});
			m_originalOtherRing = std::exchange(items[otherRingId], ItemType {});
		}

		void TearDown() override {
			auto &items = Item::items.getItems();
			items[ringId] = std::move(m_originalRing);
			items[otherRingId] = std::move(m_originalOtherRing);
			items.resize(m_originalSize);
		}

		static std::shared_ptr<MoveEvent> makeEvent(MoveEvent_t type, bool fromXml, uint32_t level = 0) {
			const auto event = std::make_shared<MoveEvent>();
			event->setEventType(type);
			event->setFromXml(fromXml);
			if (level != 0) {
				event->setRequiredLevel(level);
				event->setWieldInfo(WIELDINFO_LEVEL);
			}
			return event;
		}

		std::shared_ptr<MoveEvent> addForItem(uint16_t itemId, MoveEvent_t type, bool fromXml, uint32_t level = 0) {
			const auto event = makeEvent(type, fromXml, level);
			event->setItemId(itemId);
			EXPECT_TRUE(m_events.registerLuaItemEvent(event));
			return event;
		}

		std::shared_ptr<MoveEvent> findEvent(uint16_t itemId, MoveEvent_t type) {
			return m_events.getEvent(std::make_shared<Item>(itemId), type);
		}

		MoveEvents &events() {
			return m_events;
		}

	private:
		MoveEvents m_events;
		size_t m_originalSize = 0;
		ItemType m_originalRing;
		ItemType m_originalOtherRing;
	};
} // namespace

TEST_F(MoveEventsTest, ReadingTheItemsAgainKeepsTheEventsOfTheScripts) {
	const auto script = addForItem(ringId, MOVE_EVENT_STEP_IN, false);
	addForItem(ringId, MOVE_EVENT_STEP_OUT, true);
	addForItem(otherRingId, MOVE_EVENT_STEP_IN, true);
	const auto unique = makeEvent(MOVE_EVENT_STEP_IN, false);
	unique->setUniqueId(ringUniqueId);
	ASSERT_TRUE(events().registerLuaUniqueEvent(unique));
	const auto onPosition = makeEvent(MOVE_EVENT_STEP_IN, false);
	onPosition->setPosition(Position(100, 100, 7));
	ASSERT_TRUE(events().registerLuaPositionEvent(onPosition));

	events().clearItemsXml();

	EXPECT_EQ(findEvent(ringId, MOVE_EVENT_STEP_IN), script);
	EXPECT_EQ(findEvent(ringId, MOVE_EVENT_STEP_OUT), nullptr);
	EXPECT_FALSE(events().hasItemId(otherRingId));
	EXPECT_TRUE(events().hasUniqueId(ringUniqueId));
	EXPECT_TRUE(events().hasPosition(Position(100, 100, 7)));
}

TEST_F(MoveEventsTest, ClearingTheScriptsKeepsTheEventsOfTheItems) {
	addForItem(ringId, MOVE_EVENT_STEP_IN, false);
	const auto fromXml = addForItem(ringId, MOVE_EVENT_STEP_OUT, true);
	addForItem(otherRingId, MOVE_EVENT_STEP_IN, false);

	events().clearScripts();

	EXPECT_EQ(findEvent(ringId, MOVE_EVENT_STEP_IN), nullptr);
	EXPECT_EQ(findEvent(ringId, MOVE_EVENT_STEP_OUT), fromXml);
	EXPECT_FALSE(events().hasItemId(otherRingId));
}

TEST_F(MoveEventsTest, TheEventOfTheItemsStaysBeforeTheOneOfTheScripts) {
	const auto addForSlot = [this](uint32_t slot, bool fromXml) {
		const auto event = makeEvent(MOVE_EVENT_EQUIP, fromXml);
		event->setItemId(ringId);
		event->setSlot(slot);
		EXPECT_TRUE(events().registerLuaItemEvent(event));
		return event;
	};
	addForSlot(SLOTP_WHEREEVER, true);
	addForSlot(SLOTP_RING, false);

	events().clearItemsXml();
	const auto readAgain = addForSlot(SLOTP_WHEREEVER, true);

	EXPECT_EQ(findEvent(ringId, MOVE_EVENT_EQUIP), readAgain);
}

TEST_F(MoveEventsTest, TheRequirementsOfTheScriptsComeBackToTheItems) {
	addForItem(ringId, MOVE_EVENT_EQUIP, false, 100);
	addForItem(otherRingId, MOVE_EVENT_EQUIP, true, 50);

	Items readAgain;
	readAgain.getItems().resize(otherRingId + 1);
	events().restoreScriptRequirements(readAgain);

	EXPECT_EQ(readAgain.getItemType(ringId).minReqLevel, 100);
	EXPECT_EQ(readAgain.getItemType(ringId).wieldInfo, WIELDINFO_LEVEL);
	EXPECT_EQ(readAgain.getItemType(otherRingId).minReqLevel, 0);

	// A list without the item is not changed.
	Items withoutTheItem;
	withoutTheItem.getItems().resize(1);
	events().restoreScriptRequirements(withoutTheItem);
	EXPECT_EQ(withoutTheItem.getItemType(0).minReqLevel, 0);
}
