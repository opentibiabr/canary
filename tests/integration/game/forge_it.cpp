/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "config/configmanager.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/items.hpp"
#include "items/items_classification.hpp"
#include "utils/tools.hpp"
#include "utils/utils_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <fmt/format.h>
#endif

namespace {
	constexpr char kTestPathSuffix1[] = "\\tests\\integration\\game\\forge_it.cpp";
	constexpr char kTestPathSuffix2[] = "/tests/integration/game/forge_it.cpp";

	std::string detectRepoRoot() {
		std::string filePath = __FILE__;
		const auto markerPos1 = filePath.find(kTestPathSuffix1);
		if (markerPos1 != std::string::npos) {
			return filePath.substr(0, markerPos1);
		}

		const auto markerPos2 = filePath.find(kTestPathSuffix2);
		if (markerPos2 != std::string::npos) {
			return filePath.substr(0, markerPos2);
		}

		auto repoMarkerPos = filePath.find("\\tests\\");
		if (repoMarkerPos != std::string::npos) {
			return filePath.substr(0, repoMarkerPos);
		}

		repoMarkerPos = filePath.find("/tests/");
		if (repoMarkerPos != std::string::npos) {
			return filePath.substr(0, repoMarkerPos);
		}
		return {};
	}

	bool hasItem(const Player &player, uint16_t itemId, uint8_t tier = 0) {
		for (const auto &item : player.getAllInventoryItems(false)) {
			if (!item) {
				continue;
			}
			if (item->getID() == itemId && item->getTier() == tier) {
				return true;
			}
		}
		return false;
	}

	size_t countItem(const Player &player, uint16_t itemId, uint8_t tier = 0) {
		size_t total = 0;
		for (const auto &item : player.getAllInventoryItems(false)) {
			if (!item) {
				continue;
			}
			if (item->getID() == itemId && item->getTier() == tier) {
				++total;
			}
		}
		return total;
	}

	struct ForgeIntegrationState {
		ForgeIntegrationState() {
			originalItemTypeSize = Item::items.getItems().size();

			firstForgeItemId = static_cast<uint16_t>(originalItemTypeSize + 10);
			secondForgeItemId = static_cast<uint16_t>(firstForgeItemId + 1);
			donorItemId = static_cast<uint16_t>(firstForgeItemId + 2);
			receiveItemId = static_cast<uint16_t>(firstForgeItemId + 3);
			firstConvergenceItemId = static_cast<uint16_t>(firstForgeItemId + 4);
			secondConvergenceItemId = static_cast<uint16_t>(firstForgeItemId + 5);
			otherSlotConvergenceItemId = static_cast<uint16_t>(firstForgeItemId + 6);

			auto &items = Item::items.getItems();
			items.resize(firstForgeItemId + 20);

			// Created first, so the classification picked below is another one.
			auto* convergenceClassification = g_game().getItemsClassification(convergenceClassificationId, true);
			if (convergenceClassification == nullptr) {
				ready = false;
				return;
			}
			convergenceClassification->addTier(2, 4, 320, convergenceFusionPrice, 700);

			classificationId = pickAvailableClassificationId();
			auto* classification = g_game().getItemsClassification(classificationId, true);
			if (classification == nullptr) {
				ready = false;
				return;
			}
			classification->addTier(1, 3, 200, 140, 120);
			classification->addTier(2, 4, 320, 160, 140);

			setupItemType(firstForgeItemId);
			setupItemType(secondForgeItemId);
			setupItemType(donorItemId);
			setupItemType(receiveItemId);
			setupConvergenceItemType(firstConvergenceItemId, SLOTP_HAND);
			setupConvergenceItemType(secondConvergenceItemId, SLOTP_TWO_HAND);
			setupConvergenceItemType(otherSlotConvergenceItemId, SLOTP_ARMOR);
			ready = true;
		}

		~ForgeIntegrationState() {
			auto &items = Item::items.getItems();
			if (items.size() > originalItemTypeSize) {
				items.resize(originalItemTypeSize);
			}
		}

		[[nodiscard]] const ItemClassification* getClassification() const {
			if (!ready) {
				return nullptr;
			}
			return g_game().getItemsClassification(classificationId, true);
		}

		[[nodiscard]] bool isReady() const {
			return ready;
		}

		[[nodiscard]] uint16_t fusionCostForTier(uint8_t tier) const {
			const auto* classification = getClassification();
			if (!classification || !classification->tiers.contains(tier)) {
				return 0;
			}
			return static_cast<uint16_t>(classification->tiers.at(tier).regularPrice);
		}

		uint16_t firstForgeItemId {};
		uint16_t secondForgeItemId {};
		uint16_t donorItemId {};
		uint16_t receiveItemId {};
		uint16_t firstConvergenceItemId {};
		uint16_t secondConvergenceItemId {};
		uint16_t otherSlotConvergenceItemId {};
		static constexpr uint8_t convergenceClassificationId = 4;
		static constexpr uint64_t convergenceFusionPrice = 500;
		uint8_t classificationId {};
		bool ready = false;

	private:
		size_t originalItemTypeSize {};

		[[nodiscard]] uint8_t pickAvailableClassificationId() const {
			const auto &classifications = g_game().getItemsClassifications();
			for (uint16_t id = 1; id <= 255; ++id) {
				bool exists = false;
				for (const auto* classification : classifications) {
					if (classification && classification->id == static_cast<uint8_t>(id)) {
						exists = true;
						break;
					}
				}
				if (!exists) {
					return static_cast<uint8_t>(id);
				}
			}
			return 1;
		}

		void setupItemType(uint16_t itemId) const {
			auto &itemType = Item::items.getItemType(itemId);
			itemType = ItemType {};
			itemType.id = itemId;
			itemType.name = "Forge test item";
			itemType.pickupable = true;
			itemType.movable = true;
			itemType.slotPosition = 0;
			itemType.type = ITEM_TYPE_TOOLS;
			itemType.upgradeClassification = classificationId;
		}

		void setupConvergenceItemType(uint16_t itemId, uint32_t slotPosition) const {
			setupItemType(itemId);
			auto &itemType = Item::items.getItemType(itemId);
			itemType.slotPosition = slotPosition;
			itemType.upgradeClassification = convergenceClassificationId;
		}
	};

} // namespace

class ForgeIntegrationTest : public ::testing::Test {
protected:
	static void SetUpTestSuite() {
		suiteReady = false;
		skipReason.clear();

		repositoryRoot = detectRepoRoot();
		if (repositoryRoot.empty()) {
			skipReason = "Repository root was not detected from test source path.";
			return;
		}

		state = std::make_unique<ForgeIntegrationState>();
		if (!state || !state->isReady()) {
			skipReason = "Forge test state setup failed.";
			return;
		}

		nextPlayerGuid = 1000u;
		suiteReady = true;
	}

	static void TearDownTestSuite() {
		state.reset();
	}

	void SetUp() override {
		if (!suiteReady) {
			GTEST_SKIP() << skipReason;
		}

		auto currentPlayer = std::make_shared<Player>(nullptr);
		auto currentGroup = std::make_shared<Group>();
		currentGroup->id = 1;
		currentGroup->name = "Test Player Group";
		currentGroup->access = false;
		currentGroup->maxDepotItems = 2000;
		currentGroup->maxVipEntries = 100;
		currentPlayer->setGroup(currentGroup);

		currentPlayer->setGUID(nextPlayerGuid++);
		currentPlayer->setID();
		currentPlayer->setName("ForgeItPlayer" + std::to_string(currentPlayer->getGUID()));
		g_game().addPlayer(currentPlayer);
		player = std::move(currentPlayer);
	}

	void TearDown() override {
		if (player) {
			g_game().removePlayer(player);
		}
		player.reset();
	}

	static void seedGameRng(uint32_t seed) {
		getRandomGenerator().seed(seed);
	}

	const ForgeIntegrationState &testState() const {
		return *state;
	}

	void ensureBackpack() const {
		const auto &backpack = Item::CreateItem(ITEM_BACKPACK, 1);
		ASSERT_NE(nullptr, backpack);
		EXPECT_EQ(RETURNVALUE_NOERROR, g_game().internalPlayerAddItem(player, backpack, false, CONST_SLOT_BACKPACK));
		ASSERT_NE(nullptr, player->getBackpack());
	}

	void addPlayerItemBackpack(uint16_t itemId, uint8_t tier, uint8_t count = 1) const {
		for (uint8_t i = 0; i < count; ++i) {
			const auto &item = Item::CreateItem(itemId, 1);
			ASSERT_NE(nullptr, item);
			item->setTier(tier);
			EXPECT_EQ(RETURNVALUE_NOERROR, g_game().internalPlayerAddItem(player, item, false, CONST_SLOT_BACKPACK));
		}
	}

	void fillBackpackWithCopies(uint16_t itemId) const {
		ASSERT_NE(nullptr, player->getBackpack());
		while (player->getFreeBackpackSlots() > 0) {
			const auto &item = Item::CreateItem(itemId, 1);
			ASSERT_NE(nullptr, item);
			item->setTier(1);
			EXPECT_EQ(RETURNVALUE_NOERROR, g_game().internalPlayerAddItem(player, item, false, CONST_SLOT_BACKPACK));
		}
	}

	void setPlayerResources(uint64_t dust, uint64_t bankBalance) const {
		player->setForgeDusts(dust);
		player->setBankBalance(bankBalance);
	}

	inline static std::unique_ptr<ForgeIntegrationState> state;
	inline static uint32_t nextPlayerGuid = 1;
	inline static std::string repositoryRoot {};
	inline static bool suiteReady = false;
	inline static std::string skipReason {};
	std::shared_ptr<Player> player;
};

TEST_F(ForgeIntegrationTest, ForgeFuseItemsViaGameFlowAddsExaltationChestAndConsumesInputs) {
	ensureBackpack();
	const auto &fixture = testState();

	seedGameRng(1337);
	const uint64_t dustCost = g_configManager().getNumber(FORGE_FUSION_DUST_COST);
	const uint64_t goldCost = fixture.fusionCostForTier(2);
	setPlayerResources(dustCost + 5, goldCost + 7);
	addPlayerItemBackpack(fixture.firstForgeItemId, 1, 3);

	const auto startDust = player->getForgeDusts();
	const auto startBalance = player->getBankBalance();
	const auto startChest = countItem(*player, ITEM_EXALTATION_CHEST, 0);
	const auto startFirstTier = countItem(*player, fixture.firstForgeItemId, 1);

	player->forgeFuseItems(ForgeAction_t::FUSION, fixture.firstForgeItemId, 1, fixture.firstForgeItemId, true, false, false, 0, 0);

	EXPECT_EQ(player->getForgeDusts(), startDust - dustCost);
	EXPECT_EQ(player->getBankBalance(), startBalance - goldCost);
	EXPECT_GT(countItem(*player, ITEM_EXALTATION_CHEST, 0), startChest);
	EXPECT_EQ(countItem(*player, fixture.firstForgeItemId, 1), startFirstTier - 2u);
}

TEST_F(ForgeIntegrationTest, ForgeTransferItemTierViaGameFlowTransfersHigherTierIntoExaltationChest) {
	ensureBackpack();
	const auto &fixture = testState();

	const uint8_t transferToTier = 1;
	const uint8_t transferFromTier = 2;
	const auto* classification = fixture.getClassification();
	ASSERT_NE(nullptr, classification);
	const auto transferCoreCost = classification->tiers.contains(transferToTier) ? classification->tiers.at(transferToTier).corePrice : 0;
	const auto transferGoldCost = fixture.fusionCostForTier(transferFromTier);
	const uint64_t dustCost = g_configManager().getNumber(FORGE_TRANSFER_DUST_COST);

	setPlayerResources(dustCost, transferGoldCost + 7);
	const auto startDust = player->getForgeDusts();
	const auto startBalance = player->getBankBalance();
	const auto startChest = countItem(*player, ITEM_EXALTATION_CHEST, 0);

	addPlayerItemBackpack(fixture.donorItemId, transferFromTier);
	addPlayerItemBackpack(fixture.receiveItemId, 0);

	const auto &forgeCore = Item::CreateItem(ITEM_FORGE_CORE, transferCoreCost);
	ASSERT_NE(nullptr, forgeCore);
	ASSERT_EQ(RETURNVALUE_NOERROR, g_game().internalPlayerAddItem(player, forgeCore, false, CONST_SLOT_BACKPACK));

	player->forgeTransferItemTier(ForgeAction_t::TRANSFER, fixture.donorItemId, transferFromTier, fixture.receiveItemId, false);

	EXPECT_EQ(player->getForgeDusts(), startDust - dustCost);
	EXPECT_EQ(player->getBankBalance(), startBalance - transferGoldCost);
	EXPECT_FALSE(hasItem(*player, fixture.donorItemId, transferFromTier));
	EXPECT_FALSE(hasItem(*player, fixture.receiveItemId, 0));
	EXPECT_TRUE(hasItem(*player, fixture.receiveItemId, 1));
	EXPECT_GT(countItem(*player, ITEM_EXALTATION_CHEST, 0), startChest);
}

TEST_F(ForgeIntegrationTest, ForgeFuseItemsFromGameFlowFailsWhenBackpackIsFull) {
	ensureBackpack();
	const auto &fixture = testState();

	setPlayerResources(10, 1000);
	const auto startDust = player->getForgeDusts();
	const auto startBalance = player->getBankBalance();

	addPlayerItemBackpack(fixture.firstForgeItemId, 1, 2);
	fillBackpackWithCopies(fixture.receiveItemId);

	ASSERT_EQ(0u, player->getFreeBackpackSlots());

	player->forgeFuseItems(ForgeAction_t::FUSION, fixture.firstForgeItemId, 1, fixture.firstForgeItemId, true, false, false, 0, 0);

	EXPECT_FALSE(hasItem(*player, ITEM_EXALTATION_CHEST));
	EXPECT_EQ(player->getBankBalance(), startBalance);
	EXPECT_EQ(player->getForgeDusts(), startDust);
	EXPECT_EQ(2u, countItem(*player, fixture.firstForgeItemId, 1));
}

// Regression (forge fusion same-item double-removal):
// Real fusion combines two copies of the SAME item id + tier. getForgeItemFromId
// returns the first inventory match, so resolving BOTH forging items before removing
// either must still yield two DISTINCT instances. Otherwise the second internalRemoveItem
// operates on the already-removed instance and fails with
// "[Log 2] Failed to remove forge item ... from player". The pre-existing success test
// uses two DIFFERENT ids, so it never exercised this path.
TEST_F(ForgeIntegrationTest, ForgeFuseItemsWithIdenticalItemIdConsumesTwoDistinctCopies) {
	ensureBackpack();
	const auto &fixture = testState();

	seedGameRng(1337);
	const uint64_t dustCost = g_configManager().getNumber(FORGE_FUSION_DUST_COST);
	const uint64_t goldCost = fixture.fusionCostForTier(2);
	setPlayerResources(dustCost + 5, goldCost + 7);

	// Two copies of the SAME item id at the same tier - the real fusion scenario.
	addPlayerItemBackpack(fixture.firstForgeItemId, 1, 2);

	const auto startDust = player->getForgeDusts();
	const auto startBalance = player->getBankBalance();
	const auto startChest = countItem(*player, ITEM_EXALTATION_CHEST, 0);
	ASSERT_EQ(2u, countItem(*player, fixture.firstForgeItemId, 1));

	player->forgeFuseItems(ForgeAction_t::FUSION, fixture.firstForgeItemId, 1, fixture.firstForgeItemId, true, false, false, 0, 0);

	// Both inputs consumed (the bug removed only the first copy then aborted).
	EXPECT_EQ(0u, countItem(*player, fixture.firstForgeItemId, 1));
	EXPECT_GT(countItem(*player, ITEM_EXALTATION_CHEST, 0), startChest);
	EXPECT_EQ(player->getForgeDusts(), startDust - dustCost);
	EXPECT_EQ(player->getBankBalance(), startBalance - goldCost);
}

// Regression guard: with only ONE matching item, fusion must abort BEFORE mutating
// anything. The buggy ordering returned the same (non-null) instance twice, so it
// added the exaltation chest and removed the single copy before failing on the second
// removal, leaving partial state. The fix makes the second lookup return nullptr, so
// the null-check aborts before any inventory/resource mutation.
TEST_F(ForgeIntegrationTest, ForgeFuseItemsWithSingleCopyAbortsBeforeMutating) {
	ensureBackpack();
	const auto &fixture = testState();

	const uint64_t dustCost = g_configManager().getNumber(FORGE_FUSION_DUST_COST);
	const uint64_t goldCost = fixture.fusionCostForTier(2);
	setPlayerResources(dustCost + 5, goldCost + 7);

	addPlayerItemBackpack(fixture.firstForgeItemId, 1, 1); // only one copy

	const auto startDust = player->getForgeDusts();
	const auto startBalance = player->getBankBalance();

	player->forgeFuseItems(ForgeAction_t::FUSION, fixture.firstForgeItemId, 1, fixture.firstForgeItemId, true, false, false, 0, 0);

	EXPECT_FALSE(hasItem(*player, ITEM_EXALTATION_CHEST));
	EXPECT_TRUE(hasItem(*player, fixture.firstForgeItemId, 1));
	EXPECT_EQ(player->getForgeDusts(), startDust);
	EXPECT_EQ(player->getBankBalance(), startBalance);
}

// Regression guard for forgeTransferItemTier (same reordering as 519ab0c):
// donor and receive are resolved before either is removed. When the donor and receive
// share the SAME item id (donor at a higher tier, receive at tier 0), the receive lookup
// must resolve to the DISTINCT tier-0 instance and not alias the donor. The transfer must
// succeed, consuming the donor (tier 2) and the receive (tier 0) and producing a tier-1
// copy of the receive id inside the exaltation chest.
TEST_F(ForgeIntegrationTest, ForgeTransferItemTierWithIdenticalItemIdUsesDistinctCopies) {
	ensureBackpack();
	const auto &fixture = testState();

	const uint8_t transferToTier = 1;
	const uint8_t transferFromTier = 2;
	const auto* classification = fixture.getClassification();
	ASSERT_NE(nullptr, classification);
	const auto transferCoreCost = classification->tiers.contains(transferToTier) ? classification->tiers.at(transferToTier).corePrice : 0;
	const auto transferGoldCost = fixture.fusionCostForTier(transferFromTier);
	const uint64_t dustCost = g_configManager().getNumber(FORGE_TRANSFER_DUST_COST);

	setPlayerResources(dustCost, transferGoldCost + 7);
	const auto startDust = player->getForgeDusts();
	const auto startBalance = player->getBankBalance();
	const auto startChest = countItem(*player, ITEM_EXALTATION_CHEST, 0);

	// Donor (tier 2) and receive (tier 0) share the same item id.
	addPlayerItemBackpack(fixture.donorItemId, transferFromTier);
	addPlayerItemBackpack(fixture.donorItemId, 0);

	const auto &forgeCore = Item::CreateItem(ITEM_FORGE_CORE, transferCoreCost);
	ASSERT_NE(nullptr, forgeCore);
	ASSERT_EQ(RETURNVALUE_NOERROR, g_game().internalPlayerAddItem(player, forgeCore, false, CONST_SLOT_BACKPACK));

	player->forgeTransferItemTier(ForgeAction_t::TRANSFER, fixture.donorItemId, transferFromTier, fixture.donorItemId, false);

	EXPECT_EQ(player->getForgeDusts(), startDust - dustCost);
	EXPECT_EQ(player->getBankBalance(), startBalance - transferGoldCost);
	EXPECT_FALSE(hasItem(*player, fixture.donorItemId, transferFromTier));
	EXPECT_FALSE(hasItem(*player, fixture.donorItemId, 0));
	EXPECT_TRUE(hasItem(*player, fixture.donorItemId, transferToTier));
	EXPECT_GT(countItem(*player, ITEM_EXALTATION_CHEST, 0), startChest);
}

// Regression guard: with only ONE matching item, a transfer that reuses that id for both
// donor and receive must abort without mutating inventory or resources. Without the
// exclude guard the receive lookup could alias the single donor instance and lead to a
// double removal. The fix makes the receive lookup return nullptr, aborting cleanly.
TEST_F(ForgeIntegrationTest, ForgeTransferItemTierWithSingleCopyAbortsBeforeMutating) {
	ensureBackpack();
	const auto &fixture = testState();

	const uint8_t transferFromTier = 2;
	const auto* classification = fixture.getClassification();
	ASSERT_NE(nullptr, classification);
	const uint64_t dustCost = g_configManager().getNumber(FORGE_TRANSFER_DUST_COST);

	setPlayerResources(dustCost + 5, 1000);
	const auto startDust = player->getForgeDusts();
	const auto startBalance = player->getBankBalance();

	// Only a single tier-2 copy exists; no tier-0 receive candidate.
	addPlayerItemBackpack(fixture.donorItemId, transferFromTier, 1);

	player->forgeTransferItemTier(ForgeAction_t::TRANSFER, fixture.donorItemId, transferFromTier, fixture.donorItemId, false);

	EXPECT_FALSE(hasItem(*player, ITEM_EXALTATION_CHEST));
	EXPECT_TRUE(hasItem(*player, fixture.donorItemId, transferFromTier));
	EXPECT_EQ(player->getForgeDusts(), startDust);
	EXPECT_EQ(player->getBankBalance(), startBalance);
}

// The full cost is required for every roll, also when the bonus does not spend one of the resources.
TEST_F(ForgeIntegrationTest, ForgeFuseItemsRequiresTheFullCostForEveryRoll) {
	ensureBackpack();
	const auto &fixture = testState();

	const uint64_t dustCost = g_configManager().getNumber(FORGE_FUSION_DUST_COST);
	const uint64_t goldCost = fixture.fusionCostForTier(2);
	ASSERT_GT(dustCost, 0u);
	ASSERT_GT(goldCost, 0u);
	addPlayerItemBackpack(fixture.firstForgeItemId, 1, 2);

	struct Request {
		uint64_t dust;
		uint64_t gold;
		uint8_t coreCount;
	};
	const std::array<Request, 3> requests { {
		{ dustCost - 1, goldCost, 0 },
		{ dustCost, goldCost - 1, 0 },
		{ dustCost, goldCost, 1 },
	} };

	for (const auto &[dust, gold, coreCount] : requests) {
		for (const bool success : { true, false }) {
			for (uint8_t bonus = 0; bonus <= 7; ++bonus) {
				SCOPED_TRACE(fmt::format("dust {}, gold {}, cores {}, success {}, bonus {}", dust, gold, coreCount, success, bonus));
				setPlayerResources(dust, gold);

				player->forgeFuseItems(ForgeAction_t::FUSION, fixture.firstForgeItemId, 1, fixture.firstForgeItemId, success, false, false, bonus, coreCount);

				EXPECT_FALSE(hasItem(*player, ITEM_EXALTATION_CHEST));
				EXPECT_EQ(2u, countItem(*player, fixture.firstForgeItemId, 1));
				EXPECT_EQ(player->getForgeDusts(), dust);
				EXPECT_EQ(player->getBankBalance(), gold);
			}
		}
	}
}

TEST_F(ForgeIntegrationTest, ForgeFuseItemsKeepsTheDustWithTheDustBonus) {
	ensureBackpack();
	const auto &fixture = testState();

	const uint64_t dustCost = g_configManager().getNumber(FORGE_FUSION_DUST_COST);
	setPlayerResources(dustCost, fixture.fusionCostForTier(2));
	addPlayerItemBackpack(fixture.firstForgeItemId, 1, 2);

	player->forgeFuseItems(ForgeAction_t::FUSION, fixture.firstForgeItemId, 1, fixture.firstForgeItemId, true, false, false, 1, 0);

	EXPECT_TRUE(hasItem(*player, fixture.firstForgeItemId, 2));
	EXPECT_EQ(player->getForgeDusts(), dustCost);
	EXPECT_EQ(player->getBankBalance(), 0u);
}

TEST_F(ForgeIntegrationTest, ForgeFuseItemsRejectsItemsTheForgeDoesNotOffer) {
	ensureBackpack();
	const auto &fixture = testState();
	setPlayerResources(100000, 100000);

	struct Pair {
		uint16_t firstItemId;
		uint16_t secondItemId;
		bool convergence;
	};
	const std::array<Pair, 3> pairs { {
		{ fixture.firstForgeItemId, fixture.secondForgeItemId, false },
		{ fixture.firstForgeItemId, fixture.secondForgeItemId, true },
		{ fixture.firstConvergenceItemId, fixture.otherSlotConvergenceItemId, true },
	} };
	for (const auto itemId : { fixture.firstForgeItemId, fixture.secondForgeItemId, fixture.firstConvergenceItemId, fixture.otherSlotConvergenceItemId }) {
		addPlayerItemBackpack(itemId, 1);
	}

	for (const auto &[firstItemId, secondItemId, convergence] : pairs) {
		SCOPED_TRACE(fmt::format("first {}, second {}, convergence {}", firstItemId, secondItemId, convergence));
		player->forgeFuseItems(ForgeAction_t::FUSION, firstItemId, 1, secondItemId, true, false, convergence, 0, 0);

		EXPECT_FALSE(hasItem(*player, ITEM_EXALTATION_CHEST));
		EXPECT_TRUE(hasItem(*player, firstItemId, 1));
		EXPECT_TRUE(hasItem(*player, secondItemId, 1));
		EXPECT_EQ(player->getForgeDusts(), 100000u);
		EXPECT_EQ(player->getBankBalance(), 100000u);
	}
}

// One and two handed weapons are offered together in a convergence fusion.
TEST_F(ForgeIntegrationTest, ForgeConvergenceFusionAcceptsDifferentWeapons) {
	ensureBackpack();
	const auto &fixture = testState();

	const uint64_t dustCost = g_configManager().getNumber(FORGE_CONVERGENCE_FUSION_DUST_COST);
	setPlayerResources(dustCost, ForgeIntegrationState::convergenceFusionPrice);
	addPlayerItemBackpack(fixture.firstConvergenceItemId, 1);
	addPlayerItemBackpack(fixture.secondConvergenceItemId, 1);

	player->forgeFuseItems(ForgeAction_t::FUSION, fixture.firstConvergenceItemId, 1, fixture.secondConvergenceItemId, true, false, true, 0, 0);

	EXPECT_TRUE(hasItem(*player, fixture.firstConvergenceItemId, 2));
	EXPECT_FALSE(hasItem(*player, fixture.secondConvergenceItemId, 1));
	EXPECT_EQ(player->getForgeDusts(), 0u);
	EXPECT_EQ(player->getBankBalance(), 0u);
}

TEST_F(ForgeIntegrationTest, ForgeConvergenceTransferRejectsOtherClassifications) {
	ensureBackpack();
	const auto &fixture = testState();
	setPlayerResources(100000, 100000);
	addPlayerItemBackpack(fixture.donorItemId, 2);
	addPlayerItemBackpack(fixture.receiveItemId, 0);
	const auto &forgeCores = Item::CreateItem(ITEM_FORGE_CORE, 10);
	ASSERT_NE(nullptr, forgeCores);
	ASSERT_EQ(RETURNVALUE_NOERROR, g_game().internalPlayerAddItem(player, forgeCores, false, CONST_SLOT_BACKPACK));

	player->forgeTransferItemTier(ForgeAction_t::TRANSFER, fixture.donorItemId, 2, fixture.receiveItemId, true);

	EXPECT_FALSE(hasItem(*player, ITEM_EXALTATION_CHEST));
	EXPECT_TRUE(hasItem(*player, fixture.donorItemId, 2));
	EXPECT_TRUE(hasItem(*player, fixture.receiveItemId, 0));
	EXPECT_EQ(player->getForgeDusts(), 100000u);
	EXPECT_EQ(player->getBankBalance(), 100000u);
}
