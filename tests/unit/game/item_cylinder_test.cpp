/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "items/containers/mailbox/mailbox.hpp"
#include "items/trashholder.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
	#include <string>
	#include <utility>
	#include <vector>
#endif

#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "game/movement/teleport.hpp"
#include "injection_fixture.hpp"
#include "items/containers/inbox/inbox.hpp"
#include "items/tile.hpp"

namespace {
	constexpr uint16_t boxId = 1;
	constexpr uint16_t stoneId = 2;
	const std::string receiverName = "Mail Receiver";

	/// A tile with one item that receives the others, and a player who can receive mail.
	class ItemCylinderTest : public testing::Test {
	protected:
		void SetUp() override {
			m_otherTypes = std::exchange(Item::items.getItems(), std::vector<ItemType>(ITEM_LABEL + 1));
			for (const uint16_t id : { boxId, stoneId, static_cast<uint16_t>(ITEM_PARCEL), static_cast<uint16_t>(ITEM_PARCEL_STAMPED), static_cast<uint16_t>(ITEM_LETTER), static_cast<uint16_t>(ITEM_LETTER_STAMPED), static_cast<uint16_t>(ITEM_LABEL) }) {
				auto &type = Item::items.getItemType(id);
				type.id = id;
				type.movable = id != boxId;
				type.pickupable = id != boxId;
			}

			m_receiver = std::make_shared<Player>(nullptr);
			m_receiver->setName(receiverName);
			m_receiver->setGUID(930001);
			m_receiver->setID();
			g_game().addPlayer(m_receiver);

			// The map keeps its tiles, so each test has its own.
			m_tile = g_game().map.getOrCreateTile(Position(3100, 3000 + ++s_row, 7), true);
		}

		void TearDown() override {
			for (const auto &item : m_items) {
				if (item->getParent() == m_tile) {
					m_tile->removeThing(item, 1);
				}
			}
			m_items.clear();
			g_game().removePlayer(m_receiver);
			m_receiver.reset();
			Item::items.getItems() = std::move(m_otherTypes);
		}

		template <typename Box>
		std::shared_ptr<Box> place() {
			const auto box = std::make_shared<Box>(boxId);
			put(box);
			return box;
		}

		void put(const std::shared_ptr<Item> &item) {
			m_tile->internalAddThing(item);
			m_items.push_back(item);
		}

		static std::shared_ptr<Item> write(uint16_t id, const std::string &text) {
			const auto item = std::make_shared<Item>(id);
			if (!text.empty()) {
				item->setAttribute(ItemAttribute_t::TEXT, text);
			}
			return item;
		}

		static std::shared_ptr<Container> pack(const std::vector<std::shared_ptr<Item>> &items) {
			const auto parcel = std::make_shared<Container>(ITEM_PARCEL, 10);
			for (const auto &item : items) {
				parcel->internalAddThing(item);
			}
			return parcel;
		}

		[[nodiscard]] bool isDelivered(const std::shared_ptr<Item> &item) const {
			return item->getParent() == m_receiver->getInbox();
		}

		[[nodiscard]] bool isOnTile(const std::shared_ptr<Item> &item) const {
			return item->getParent() == m_tile;
		}

	private:
		inline static uint16_t s_row = 0;
		InjectionFixture m_injection;
		std::vector<ItemType> m_otherTypes;
		std::vector<std::shared_ptr<Item>> m_items;
		std::shared_ptr<Player> m_receiver;
		std::shared_ptr<Tile> m_tile;
	};
}

TEST_F(ItemCylinderTest, EachKindIsFoundInTheTile) {
	EXPECT_EQ(nullptr, Mailbox(boxId).getTeleport());

	const auto mailbox = place<Mailbox>();
	EXPECT_EQ(mailbox, mailbox->getTile()->getMailbox());
	EXPECT_EQ(nullptr, mailbox->getTile()->getTrashHolder());
	EXPECT_EQ(nullptr, mailbox->getTile()->getTeleportItem());

	const auto trash = place<TrashHolder>();
	EXPECT_EQ(trash, trash->getTile()->getTrashHolder());
	EXPECT_EQ(mailbox, trash->getTile()->getMailbox());
	EXPECT_EQ(trash, trash->getCylinder());
}

TEST_F(ItemCylinderTest, OnlyATeleportLimitsWhatItAnswers) {
	const auto count = [](ItemCylinder &box, uint32_t wanted) {
		uint32_t result = 77;
		const auto answer = box.queryMaxCount(0, nullptr, wanted, result, 0);
		return std::pair { answer, result };
	};
	Mailbox mailbox(boxId);
	TrashHolder trash(boxId);
	Teleport teleport(boxId);
	EXPECT_EQ(std::pair(RETURNVALUE_NOERROR, 1U), count(mailbox, 0));
	EXPECT_EQ(std::pair(RETURNVALUE_NOERROR, 50U), count(trash, 50));
	EXPECT_EQ(std::pair(RETURNVALUE_NOTPOSSIBLE, 77U), count(teleport, 50));

	EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, mailbox.queryRemove(nullptr, 1, 0));
	EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, trash.queryRemove(nullptr, 1, 0));
	EXPECT_EQ(RETURNVALUE_NOERROR, teleport.queryRemove(nullptr, 1, 0));
}

TEST_F(ItemCylinderTest, ALetterArrivesStampedWithItsText) {
	const auto mailbox = place<Mailbox>();
	const auto letter = write(ITEM_LETTER, "  Mail Receiver \nThais\nHello");
	letter->setAttribute(ItemAttribute_t::WRITER, std::string("Sender"));
	letter->setAttribute(ItemAttribute_t::DATE, 1000);
	put(letter);

	mailbox->addThing(letter);
	EXPECT_TRUE(isDelivered(letter));
	EXPECT_EQ(ITEM_LETTER_STAMPED, letter->getID());
	EXPECT_EQ("Sender", letter->getAttribute<std::string>(ItemAttribute_t::WRITER));
	EXPECT_EQ(1000, letter->getAttribute<time_t>(ItemAttribute_t::DATE));
	EXPECT_EQ("  Mail Receiver \nThais\nHello", letter->getAttribute<std::string>(ItemAttribute_t::TEXT));
}

TEST_F(ItemCylinderTest, AParcelUsesTheFirstLabelWithText) {
	const auto mailbox = place<Mailbox>();
	const auto parcel = pack({ write(ITEM_LABEL, receiverName), write(ITEM_LABEL, ""), write(stoneId, "Nobody") });
	put(parcel);

	mailbox->addThing(parcel);
	EXPECT_TRUE(isDelivered(parcel));
	EXPECT_EQ(ITEM_PARCEL_STAMPED, parcel->getID());
	EXPECT_EQ(3U, parcel->size());
}

TEST_F(ItemCylinderTest, MailWithoutAReceiverStays) {
	const auto mailbox = place<Mailbox>();
	const std::vector<std::shared_ptr<Item>> mails = {
		write(ITEM_LETTER, ""),
		write(ITEM_LETTER, "\nMail Receiver"),
		pack({}),
		pack({ write(stoneId, receiverName) }),
		pack({ write(ITEM_LABEL, "") }),
	};
	for (const auto &mail : mails) {
		put(mail);
		const auto id = mail->getID();
		mailbox->addThing(mail);
		EXPECT_TRUE(isOnTile(mail));
		EXPECT_EQ(id, mail->getID());
	}
}

TEST_F(ItemCylinderTest, AMailboxAcceptsOnlyMailWithoutOwner) {
	Mailbox mailbox(boxId);
	const auto letter = write(ITEM_LETTER, receiverName);
	EXPECT_EQ(RETURNVALUE_NOERROR, mailbox.queryAdd(0, letter, 1, 0));
	EXPECT_EQ(RETURNVALUE_NOERROR, mailbox.queryAdd(0, pack({}), 1, 0));
	EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, mailbox.queryAdd(0, write(ITEM_LETTER_STAMPED, receiverName), 1, 0));
	EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, mailbox.queryAdd(0, write(stoneId, receiverName), 1, 0));

	letter->setOwner(930001U);
	EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, mailbox.queryAdd(0, letter, 1, 0));
}

TEST_F(ItemCylinderTest, ADustbinDestroysOnlyWhatCanBeMoved) {
	const auto trash = place<TrashHolder>();
	const auto stone = write(stoneId, "");
	put(stone);
	trash->addThing(stone);
	EXPECT_FALSE(isOnTile(stone));

	trash->addThing(trash);
	EXPECT_TRUE(isOnTile(trash));
	trash->addThing(nullptr);

	const auto fixed = write(boxId, "");
	put(fixed);
	trash->addThing(fixed);
	EXPECT_TRUE(isOnTile(fixed));
}

TEST_F(ItemCylinderTest, ADustbinRefusesTheItemOfAnother) {
	TrashHolder trash(boxId);
	const auto stone = write(stoneId, "");
	EXPECT_EQ(RETURNVALUE_NOERROR, trash.queryAdd(0, stone, 1, 0));
	stone->setOwner(930001U);
	EXPECT_EQ(RETURNVALUE_ITEMISNOTYOURS, trash.queryAdd(0, stone, 1, 0));
	EXPECT_EQ(RETURNVALUE_NOERROR, trash.queryAdd(0, nullptr, 1, 0));
}
