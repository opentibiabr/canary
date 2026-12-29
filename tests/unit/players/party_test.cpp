/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019-2024 OpenTibiaBR
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <optional>
#endif

#define private public
#include "creatures/players/grouping/party.hpp"
#undef private

#include "creatures/players/player.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/in_memory_logger.hpp"

class PartyTest : public ::testing::Test {
protected:
	static constexpr uint16_t kMantraItemId = 65012;

	static void SetUpTestSuite() {
		previousTestContainer_ = DI::getTestContainer();
		InMemoryLogger::install(injector_);
		DI::setTestContainer(&injector_);

		auto &items = Item::items.getItems();
		originalItemsSize_ = items.size();
		if (kMantraItemId < originalItemsSize_) {
			originalMantraItem_.emplace(std::move(items[kMantraItemId]));
		}
		if (items.size() <= kMantraItemId) {
			items.resize(kMantraItemId + 1);
		}

		items[kMantraItemId] = ItemType {};
		items[kMantraItemId].id = kMantraItemId;
		items[kMantraItemId].mantra = 20;
	}

	static void TearDownTestSuite() {
		auto &items = Item::items.getItems();
		if (originalMantraItem_ && kMantraItemId < items.size()) {
			items[kMantraItemId] = std::move(*originalMantraItem_);
		}
		if (items.size() > originalItemsSize_) {
			items.resize(originalItemsSize_);
		}

		DI::setTestContainer(previousTestContainer_);
	}

	static void equip(const std::shared_ptr<Player> &player, Slots_t slot, const std::shared_ptr<Item> &item) {
		const std::shared_ptr<Cylinder> inventory = player;
		inventory->internalAddThing(slot, item);
	}

private:
	inline static di::extension::injector<> injector_ {};
	inline static di::extension::injector<>* previousTestContainer_ = nullptr;
	inline static size_t originalItemsSize_ = 0;
	inline static std::optional<ItemType> originalMantraItem_;
};

TEST_F(PartyTest, GetPlayersAndDisbandHandleNullEntries) {
	auto party = std::make_shared<Party>();
	auto leader = std::make_shared<Player>();
	auto member = std::make_shared<Player>();
	auto invitee = std::make_shared<Player>();

	party->m_leader = leader;
	leader->setParty(party);
	member->setParty(party);

	party->memberList.push_back(nullptr);
	party->memberList.push_back(member);
	party->inviteList.push_back(nullptr);
	party->inviteList.push_back(invitee);

	const auto players = party->getPlayers();
	ASSERT_EQ(players.size(), 2U);
	EXPECT_EQ(players[0], member);
	EXPECT_EQ(players[1], leader);

	EXPECT_NO_THROW(party->disband());
	EXPECT_EQ(party->getLeader(), nullptr);
	EXPECT_EQ(party->getMemberCount(), 0U);
	EXPECT_EQ(party->getInvitationCount(), 0U);
	EXPECT_EQ(leader->getParty(), nullptr);
	EXPECT_EQ(member->getParty(), nullptr);
}

TEST_F(PartyTest, GuidingPresenceSharesFullMantraWithoutGivingTheHolderItsOwnBuff) {
	auto party = std::make_shared<Party>();
	auto holder = std::make_shared<Player>();
	auto member = std::make_shared<Player>();

	party->m_leader = holder;
	party->m_mantraHolder = holder;
	party->memberList.push_back(member);
	holder->setParty(party);
	member->setParty(party);

	equip(holder, CONST_SLOT_HEAD, std::make_shared<Item>(kMantraItemId));
	auto memberItem = std::make_shared<Item>(kMantraItemId);
	memberItem->setAttribute(ItemAttribute_t::MANTRA, int32_t { 7 });
	equip(member, CONST_SLOT_HEAD, memberItem);

	// Exercise stale values too: the holder must be reset before it is skipped.
	holder->setBuff(BUFF_MANTRA, 5);
	member->setBuff(BUFF_MANTRA, 9);
	party->applyGuidingPresence({ holder, nullptr, member });

	EXPECT_EQ(100, holder->getBuff(BUFF_MANTRA));
	EXPECT_EQ(120, member->getBuff(BUFF_MANTRA));
	EXPECT_EQ(20, holder->getEffectiveMantra());
	EXPECT_EQ(27, member->getEffectiveMantra());

	party->disband();
}

TEST_F(PartyTest, HarmonyHealsTheInjuredAllyWithTheLowestHealth) {
	auto party = std::make_shared<Party>();
	auto monk = std::make_shared<Player>();
	auto healthy = std::make_shared<Player>();
	auto injured = std::make_shared<Player>();
	auto lowest = std::make_shared<Player>();

	party->m_leader = monk;
	party->memberList = { healthy, injured, lowest };
	for (const auto &player : { monk, healthy, injured, lowest }) {
		player->setParty(party);
	}

	// The monk is healed on its own and never counts as the ally. Members at full health do not need the heal.
	monk->changeHealth(-900, false);
	EXPECT_EQ(nullptr, monk->getHarmonyHealAlly());

	injured->changeHealth(-100, false);
	EXPECT_EQ(injured, monk->getHarmonyHealAlly());

	lowest->changeHealth(-500, false);
	EXPECT_EQ(lowest, monk->getHarmonyHealAlly());

	party->disband();
}

TEST_F(PartyTest, HarmonyHealsAnAllyAtEveryEdgeOfTheGameWindow) {
	auto party = std::make_shared<Party>();
	auto monk = std::make_shared<Player>();
	auto ally = std::make_shared<Player>();

	party->m_leader = monk;
	party->memberList = { ally };
	monk->setParty(party);
	ally->setParty(party);
	ally->changeHealth(-100, false);

	const auto monkTile = std::make_shared<DynamicTile>(Position(100, 100, 7));
	monk->setParent(monkTile);
	const auto isHealedAt = [&](const Position &position) {
		const auto tile = std::make_shared<DynamicTile>(position);
		ally->setParent(tile);
		return monk->getHarmonyHealAlly() == ally;
	};

	// The game window shows one more tile to the east and to the south.
	EXPECT_TRUE(isHealedAt(Position(92, 94, 7)));
	EXPECT_TRUE(isHealedAt(Position(109, 107, 7)));
	EXPECT_FALSE(isHealedAt(Position(91, 100, 7)));
	EXPECT_FALSE(isHealedAt(Position(110, 100, 7)));
	EXPECT_FALSE(isHealedAt(Position(100, 93, 7)));
	EXPECT_FALSE(isHealedAt(Position(100, 108, 7)));
	EXPECT_FALSE(isHealedAt(Position(100, 100, 6)));

	party->disband();
}
