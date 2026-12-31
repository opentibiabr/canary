/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#ifndef USE_PRECOMPILED_HEADERS
	#include <chrono>
	#include <cstdint>
	#include <memory>
	#include <ostream>
	#include <string>
	#include <thread>
	#include <utility>
	#include <vector>

	#include <fmt/format.h>
	#include <pugixml.hpp>
#endif

#include <gtest/gtest.h>

#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "creatures/players/vocations/vocation_data.hpp"
#include "game/game.hpp"
#include "items/containers/container.hpp"
#include "items/functions/item/item_parse.hpp"
#include "items/item.hpp"
#include "items/items.hpp"
#include "lua/creature/movement.hpp"
#include "script_events_test_fixture.hpp"
#include "utils/tools.hpp"

namespace {
	constexpr uint16_t firstTestId = 65020;
	/// Gives a bonus while it is worn, and its time runs.
	constexpr uint16_t chargedId = firstTestId;
	/// What a charged item is while nobody wears it. Its time does not run.
	constexpr uint16_t pausedId = firstTestId + 1;
	/// What a charged item becomes when its time ends. It has a smaller bonus.
	constexpr uint16_t spentId = firstTestId + 2;
	constexpr uint16_t backpackId = firstTestId + 3;
	constexpr uint16_t lastTestId = backpackId;

	constexpr Slots_t wornSlot = CONST_SLOT_RING;
	constexpr int32_t shortDuration = 10;

	/// The server changes the item when both forms have the same type, and creates another item when they do not.
	struct Forms {
		std::string name;
		bool hasPausedForm;
		bool hasSameType;

		friend std::ostream &operator<<(std::ostream &out, const Forms &value) {
			return out << value.name;
		}
	};

	/// What the equipment changes in a player.
	struct Attributes {
		int32_t axe = 0;
		int32_t magicLevel = 0;
		int32_t maxHealth = 0;
		int32_t speed = 0;
		bool regenerates = false;
		bool hasManaShield = false;

		bool operator==(const Attributes &) const = default;

		friend std::ostream &operator<<(std::ostream &out, const Attributes &value) {
			return out << "axe " << value.axe << ", magic level " << value.magicLevel << ", max health " << value.maxHealth << ", speed "
					   << value.speed << ", regenerates " << value.regenerates << ", mana shield " << value.hasManaShield;
		}
	};

	/// A real player wears items that are read as the ones of items.xml, with their events.
	class ExpiredEquipmentTest : public ScriptEventsTest, public testing::WithParamInterface<Forms> {
	protected:
		void SetUp() override {
			ScriptEventsTest::SetUp();
			// The clock of the server is zero until its first update, and then every item would expire at once.
			UPDATE_OTSYS_TIME();
			setUpItems();

			g_vocations().replaceAll({ { 1, VocationData {} } });
			m_player = createPlayer("Wearer");
			m_player->setGroup(std::make_shared<Group>());
			ASSERT_TRUE(m_player->setVocation(1));
			m_backpack = std::make_shared<Container>(backpackId);
			asCylinder(m_player)->internalAddThing(CONST_SLOT_BACKPACK, m_backpack);
		}

		void TearDown() override {
			m_backpack.reset();
			m_player.reset();
			auto &items = Item::items.getItems();
			for (size_t i = 0; i < m_originalItems.size(); ++i) {
				items[firstTestId + i] = std::move(m_originalItems[i]);
			}
			items.resize(m_originalSize);
			ScriptEventsTest::TearDown();
		}

		/// An item with little time, as it is when nobody wears it.
		[[nodiscard]] static std::shared_ptr<Item> makeItem() {
			const auto item = std::make_shared<Item>(GetParam().hasPausedForm ? pausedId : chargedId);
			item->setDuration(shortDuration);
			return item;
		}

		void wear(const std::shared_ptr<Item> &item) const {
			const auto inventory = asCylinder(m_player);
			inventory->addThing(wornSlot, item);
			inventory->postAddNotification(item, nullptr, wornSlot);
			item->startDecaying();
		}

		void moveToBackpack(const std::shared_ptr<Item> &item) const {
			const auto inventory = asCylinder(m_player);
			const auto backpack = asCylinder(m_backpack);
			inventory->removeThing(item, 1);
			backpack->addThing(0, item);
			inventory->postRemoveNotification(item, backpack, wornSlot);
			backpack->postAddNotification(item, inventory, 0);
		}

		/// Waits until the time of the item ends, and lets the server see it.
		static void expire() {
			std::this_thread::sleep_for(std::chrono::milliseconds(2 * shortDuration));
			UPDATE_OTSYS_TIME();
			EXPECT_TRUE(runWakeUp("Decay::checkDecay"));
		}

		[[nodiscard]] Attributes read() const {
			return {
				.axe = m_player->getSkillLevel(SKILL_AXE),
				.magicLevel = static_cast<int32_t>(m_player->getMagicLevel()),
				.maxHealth = m_player->getMaxHealth(),
				.speed = m_player->getSpeed(),
				.regenerates = m_player->hasCondition(CONDITION_REGENERATION),
				.hasManaShield = m_player->hasCondition(CONDITION_MANASHIELD),
			};
		}

		[[nodiscard]] static Attributes withCharged(Attributes value) {
			value.axe += 3;
			value.magicLevel += 2;
			value.maxHealth += 50 + value.maxHealth / 10;
			value.speed += 20;
			value.regenerates = true;
			return value;
		}

		[[nodiscard]] static Attributes withSpent(Attributes value) {
			value.axe += 1;
			value.speed += 5;
			value.hasManaShield = true;
			return value;
		}

		[[nodiscard]] std::shared_ptr<Item> getWorn() const {
			return m_player->getInventoryItem(wornSlot);
		}
		[[nodiscard]] const std::shared_ptr<Player> &getPlayer() const {
			return m_player;
		}
		[[nodiscard]] const std::shared_ptr<Container> &getBackpack() const {
			return m_backpack;
		}

	private:
		[[nodiscard]] static std::shared_ptr<Cylinder> asCylinder(const std::shared_ptr<Cylinder> &cylinder) {
			return cylinder;
		}

		void setUpItems() {
			auto &items = Item::items.getItems();
			m_originalSize = items.size();
			if (items.size() <= lastTestId) {
				items.resize(lastTestId + 1);
			}
			for (uint16_t id = firstTestId; id <= lastTestId; ++id) {
				m_originalItems.push_back(std::exchange(items[id], ItemType {}));
				items[id].id = id;
			}

			const auto &forms = GetParam();
			items[chargedId].type = forms.hasSameType ? ITEM_TYPE_RING : ITEM_TYPE_NONE;
			items[pausedId].type = items[chargedId].type;
			items[spentId].type = ITEM_TYPE_RING;
			items[backpackId].type = ITEM_TYPE_CONTAINER;
			items[backpackId].group = ITEM_GROUP_CONTAINER;
			items[backpackId].maxItems = 20;

			const auto attribute = [](const std::string &key, int value) {
				return fmt::format(R"(<attribute key="{}" value="{}"/>)", key, value);
			};
			readItem(
				chargedId,
				attribute("skillaxe", 3) + attribute("magiclevelpoints", 2) + attribute("maxhitpoints", 50) + attribute("maxhitpointspercent", 110)
					+ attribute("speed", 20) + attribute("healthgain", 1) + attribute("healthticks", 1000) + attribute("duration", 3600)
					+ attribute("decayto", spentId) + (forms.hasPausedForm ? attribute("transformdeequipto", pausedId) : "")
			);
			readItem(pausedId, attribute("stopduration", 1) + attribute("transformequipto", chargedId));
			readItem(spentId, attribute("skillaxe", 1) + attribute("speed", 5) + attribute("manashield", 1));
		}

		/// Reads an item for the slot of the rings, as items.xml has it.
		static void readItem(uint16_t itemId, const std::string &attributes) {
			const auto text = "<item>" + attributes + R"(<attribute key="script" value="moveevent"><attribute key="slot" value="ring"/></attribute></item>)";
			pugi::xml_document document;
			ASSERT_TRUE(document.load_string(text.c_str())) << text;
			for (const auto &node : document.child("item").children()) {
				ItemParse::initParse(asLowerCaseString(node.attribute("key").as_string()), node, node.attribute("value"), Item::items.getItemType(itemId));
			}
		}

		size_t m_originalSize = 0;
		std::vector<ItemType> m_originalItems;
		std::shared_ptr<Player> m_player;
		std::shared_ptr<Container> m_backpack;
	};
} // namespace

TEST_P(ExpiredEquipmentTest, AWornItemGivesTheBonusOfItsNewForm) {
	const auto before = read();
	wear(makeItem());
	ASSERT_EQ(getWorn()->getID(), chargedId);
	ASSERT_EQ(read(), withCharged(before));

	expire();

	ASSERT_NE(getWorn(), nullptr);
	EXPECT_EQ(getWorn()->getID(), spentId);
	EXPECT_EQ(getWorn()->getDecaying(), DECAYING_FALSE);
	EXPECT_TRUE(getPlayer()->isItemAbilityEnabled(wornSlot));
	EXPECT_EQ(read(), withSpent(before));

	moveToBackpack(getWorn());
	EXPECT_EQ(read(), before);
}

TEST_P(ExpiredEquipmentTest, ItemsThatExpireOneAfterTheOtherLeaveNothing) {
	const auto before = read();
	for (int i = 0; i < 2; ++i) {
		wear(makeItem());
		expire();
		EXPECT_EQ(read(), withSpent(before)) << "item " << i;
		moveToBackpack(getWorn());
		EXPECT_EQ(read(), before) << "item " << i;
	}
}

TEST_P(ExpiredEquipmentTest, AScriptCanRemoveTheNewFormWhileTheOldOneLeaves) {
	if (GetParam().hasSameType) {
		GTEST_SKIP() << "the item itself changes, so there is no new one to remove";
	}
	// The function of a script runs after the server took the bonus away.
	const auto event = g_moveEvents().getEvent(std::make_shared<Item>(chargedId), MOVE_EVENT_DEEQUIP);
	ASSERT_NE(event, nullptr);
	pushFunction("act() return true");
	ASSERT_TRUE(event->loadFunction());
	setAction([this] {
		const auto worn = getWorn();
		if (worn && worn->getID() == spentId) {
			EXPECT_EQ(g_game().internalRemoveItem(worn), RETURNVALUE_NOERROR);
		}
	});

	const auto before = read();
	wear(makeItem());
	expire();
	setAction(nullptr);

	EXPECT_EQ(getWorn(), nullptr);
	EXPECT_FALSE(getPlayer()->isItemAbilityEnabled(wornSlot));
	EXPECT_EQ(read(), before);

	wear(std::make_shared<Item>(chargedId));
	EXPECT_EQ(read(), withCharged(before));
}

TEST_P(ExpiredEquipmentTest, AnItemInTheBackpackChangesNothing) {
	const auto before = read();
	const auto item = std::make_shared<Item>(chargedId);
	item->setDuration(shortDuration);
	getBackpack()->internalAddThing(item);
	item->startDecaying();

	expire();

	ASSERT_EQ(getBackpack()->size(), 1);
	EXPECT_EQ(getBackpack()->getItemByIndex(0)->getID(), spentId);
	EXPECT_FALSE(getPlayer()->isItemAbilityEnabled(wornSlot));
	EXPECT_EQ(read(), before);
}

TEST_P(ExpiredEquipmentTest, AnItemInTheBackpackKeepsTheBonusOfTheWornOne) {
	const auto before = read();
	const auto worn = std::make_shared<Item>(chargedId);
	wear(worn);
	const auto item = std::make_shared<Item>(chargedId);
	item->setDuration(shortDuration);
	getBackpack()->internalAddThing(item);
	item->startDecaying();
	expire();

	EXPECT_EQ(getBackpack()->getItemByIndex(0)->getID(), spentId);
	EXPECT_EQ(getWorn(), worn);
	EXPECT_EQ(worn->getID(), chargedId);
	EXPECT_EQ(read(), withCharged(before));
}

TEST_P(ExpiredEquipmentTest, AnItemThatIsTakenOffInTimeKeepsItsTime) {
	const auto before = read();
	wear(std::make_shared<Item>(chargedId));
	ASSERT_EQ(read(), withCharged(before));

	const auto item = getWorn();
	moveToBackpack(item);

	EXPECT_EQ(item->getID(), GetParam().hasPausedForm ? pausedId : chargedId);
	EXPECT_GT(item->getDuration(), 0);
	EXPECT_EQ(read(), before);
}

INSTANTIATE_TEST_SUITE_P(
	Items, ExpiredEquipmentTest,
	testing::Values(
		Forms { "PausedFormAndSameType", true, true },
		Forms { "PausedFormAndOtherType", true, false },
		Forms { "NoPausedFormAndSameType", false, true },
		Forms { "NoPausedFormAndOtherType", false, false }
	),
	[](const auto &testInfo) { return testInfo.param.name; }
);
