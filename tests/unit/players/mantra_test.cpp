/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "items/item.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <filesystem>
	#include <gtest/gtest.h>
	#include <optional>
	#include <string>
#endif

class MantraTest : public ::testing::Test {
protected:
	static constexpr uint16_t kHeadItemId = 65010;
	static constexpr uint16_t kFeetItemId = 65011;
	static constexpr int32_t kExpectedMantra = 44;

	static void SetUpTestSuite() {
		originalWorkingDirectory = std::filesystem::current_path();
		std::filesystem::current_path(std::filesystem::path { TESTS_SOURCE_DIR });
		originalConfigFile = g_configManager().getConfigFileLua();
		(void)g_configManager().setConfigFileLua("tests/fixture/config/imbuements_test.lua");
		ASSERT_TRUE(g_configManager().reload());
		ASSERT_TRUE(g_vocations().reload());

		auto &items = Item::items.getItems();
		originalItemsSize = items.size();

		if (kHeadItemId < originalItemsSize) {
			originalHeadItem.emplace(std::move(items[kHeadItemId]));
		}
		if (kFeetItemId < originalItemsSize) {
			originalFeetItem.emplace(std::move(items[kFeetItemId]));
		}
		if (items.size() <= kFeetItemId) {
			items.resize(kFeetItemId + 1);
		}

		items[kHeadItemId] = ItemType {};
		items[kHeadItemId].id = kHeadItemId;
		items[kHeadItemId].mantra = 8;
		items[kHeadItemId].getAbilities().absorbPercent[combatTypeToIndex(COMBAT_FIREDAMAGE)] = 10;
		items[kFeetItemId] = ItemType {};
		items[kFeetItemId].id = kFeetItemId;
		items[kFeetItemId].mantra = 5;
	}

	static void TearDownTestSuite() {
		auto &items = Item::items.getItems();
		if (originalHeadItem && kHeadItemId < items.size()) {
			items[kHeadItemId] = std::move(*originalHeadItem);
		}
		if (originalFeetItem && kFeetItemId < items.size()) {
			items[kFeetItemId] = std::move(*originalFeetItem);
		}
		if (items.size() > originalItemsSize) {
			items.resize(originalItemsSize);
		}

		(void)g_configManager().setConfigFileLua(originalConfigFile);
		std::filesystem::current_path(originalWorkingDirectory);
		if (std::filesystem::exists(originalConfigFile)) {
			EXPECT_TRUE(g_configManager().reload());
			EXPECT_TRUE(g_vocations().reload());
		}
	}

	static std::shared_ptr<Player> makeEquippedPlayer() {
		auto player = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
		player->setGroup(std::make_shared<Group>());
		player->setFlag(PlayerFlags_t::NotGainInFight);
		EXPECT_TRUE(player->setVocation(1));
		equip(player, CONST_SLOT_HEAD, std::make_shared<Item>(kHeadItemId));
		for (const Slots_t slot : { CONST_SLOT_NECKLACE, CONST_SLOT_ARMOR, CONST_SLOT_LEGS, CONST_SLOT_RING, CONST_SLOT_AMMO }) {
			equip(player, slot, std::make_shared<Item>(kFeetItemId));
		}

		auto feet = std::make_shared<Item>(kFeetItemId);
		feet->setAttribute(ItemAttribute_t::MANTRA, int32_t { 11 });
		equip(player, CONST_SLOT_FEET, feet);
		return player;
	}

	static void equip(const std::shared_ptr<Player> &player, Slots_t slot, const std::shared_ptr<Item> &item) {
		const std::shared_ptr<Cylinder> inventory = player;
		inventory->internalAddThing(slot, item);
		player->setItemAbility(slot, true);
	}

	inline static size_t originalItemsSize = 0;
	inline static std::filesystem::path originalWorkingDirectory;
	inline static std::string originalConfigFile;
	inline static std::optional<ItemType> originalHeadItem;
	inline static std::optional<ItemType> originalFeetItem;
};

TEST_F(MantraTest, UsesAllDefensiveSlotsAndInstanceOverrides) {
	const auto player = makeEquippedPlayer();
	EXPECT_EQ(kExpectedMantra, player->getMantra());
	EXPECT_EQ(kExpectedMantra, player->getEffectiveMantra());
}

TEST_F(MantraTest, ReducesEverySupportedDirectDamageTypeByItsFlatValue) {
	const auto player = makeEquippedPlayer();
	static constexpr std::array supportedTypes = {
		COMBAT_FIREDAMAGE,
		COMBAT_EARTHDAMAGE,
		COMBAT_ENERGYDAMAGE,
		COMBAT_ICEDAMAGE,
		COMBAT_HOLYDAMAGE,
		COMBAT_DEATHDAMAGE,
		COMBAT_LIFEDRAIN,
		COMBAT_MANADRAIN,
	};

	for (const CombatType_t combatType : supportedTypes) {
		int32_t damage = 1000;
		EXPECT_FALSE(Combat::applyMantraAbsorb(player, combatType, damage));
		EXPECT_EQ(1000 - kExpectedMantra, damage);
	}

	int32_t physicalDamage = 1000;
	EXPECT_FALSE(Combat::applyMantraAbsorb(player, COMBAT_PHYSICALDAMAGE, physicalDamage));
	EXPECT_EQ(1000, physicalDamage);

	int32_t fullyAbsorbed = kExpectedMantra;
	EXPECT_TRUE(Combat::applyMantraAbsorb(player, COMBAT_FIREDAMAGE, fullyAbsorbed));
	EXPECT_EQ(0, fullyAbsorbed);
}

TEST_F(MantraTest, AppliesFlatReductionAfterEquipmentResistance) {
	const auto player = makeEquippedPlayer();
	int32_t damage = 1000;

	EXPECT_EQ(BLOCK_NONE, player->blockHit(nullptr, COMBAT_FIREDAMAGE, damage));
	const int32_t damageAfterResistanceAndMitigation = damage;
	EXPECT_LT(damageAfterResistanceAndMitigation, 1000);
	EXPECT_FALSE(Combat::applyMantraAbsorb(player, COMBAT_FIREDAMAGE, damage));
	EXPECT_EQ(damageAfterResistanceAndMitigation - kExpectedMantra, damage);
}
