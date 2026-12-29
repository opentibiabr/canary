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

#include "config/configmanager.hpp"
#include "creatures/monsters/monster.hpp"
#include "creatures/monsters/monsters.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "items/item.hpp"

namespace {
	class WeaponProficiencyEquipmentLifecycleTest : public ::testing::Test {
	protected:
		static constexpr uint16_t TEST_WEAPON_ID = 65020;
		static constexpr uint16_t TEST_SHIELD_ID = 65021;
		static constexpr uint16_t TEST_SELECTION_WEAPON_ID = 65022;
		static constexpr uint16_t TEST_PROFICIENCY_ID = 457;
		static constexpr uint16_t TEST_SELECTION_PROFICIENCY_ID = 126;

		static void SetUpTestSuite() {
			originalWorkingDirectory = std::filesystem::current_path();
			std::filesystem::current_path(std::filesystem::path { TESTS_SOURCE_DIR });
			originalConfigFile = g_configManager().getConfigFileLua();
			const auto originalConfigPath = std::filesystem::path { originalConfigFile };
			originalConfigExists = std::filesystem::exists(originalConfigPath.is_absolute() ? originalConfigPath : originalWorkingDirectory / originalConfigPath);
			(void)g_configManager().setConfigFileLua("config.lua.dist");
			ASSERT_TRUE(g_configManager().reload());
			ASSERT_TRUE(g_vocations().reload());
			ASSERT_TRUE(WeaponProficiency::loadFromJson());

			auto &items = Item::items.getItems();
			originalItemsSize = items.size();
			if (TEST_WEAPON_ID < originalItemsSize) {
				originalWeapon.emplace(std::move(items[TEST_WEAPON_ID]));
			}
			if (TEST_SHIELD_ID < originalItemsSize) {
				originalShield.emplace(std::move(items[TEST_SHIELD_ID]));
			}
			if (TEST_SELECTION_WEAPON_ID < originalItemsSize) {
				originalSelectionWeapon.emplace(std::move(items[TEST_SELECTION_WEAPON_ID]));
			}
			if (items.size() <= TEST_SELECTION_WEAPON_ID) {
				items.resize(TEST_SELECTION_WEAPON_ID + 1);
			}

			items[TEST_WEAPON_ID] = ItemType {};
			items[TEST_WEAPON_ID].id = TEST_WEAPON_ID;
			items[TEST_WEAPON_ID].weaponType = WEAPON_SWORD;
			items[TEST_WEAPON_ID].proficiencyId = TEST_PROFICIENCY_ID;
			items[TEST_SHIELD_ID] = ItemType {};
			items[TEST_SHIELD_ID].id = TEST_SHIELD_ID;
			items[TEST_SHIELD_ID].weaponType = WEAPON_SHIELD;
			items[TEST_SELECTION_WEAPON_ID] = ItemType {};
			items[TEST_SELECTION_WEAPON_ID].id = TEST_SELECTION_WEAPON_ID;
			items[TEST_SELECTION_WEAPON_ID].weaponType = WEAPON_SWORD;
			items[TEST_SELECTION_WEAPON_ID].proficiencyId = TEST_SELECTION_PROFICIENCY_ID;
		}

		static void TearDownTestSuite() {
			auto &items = Item::items.getItems();
			if (originalWeapon && TEST_WEAPON_ID < items.size()) {
				items[TEST_WEAPON_ID] = std::move(*originalWeapon);
			}
			if (originalShield && TEST_SHIELD_ID < items.size()) {
				items[TEST_SHIELD_ID] = std::move(*originalShield);
			}
			if (originalSelectionWeapon && TEST_SELECTION_WEAPON_ID < items.size()) {
				items[TEST_SELECTION_WEAPON_ID] = std::move(*originalSelectionWeapon);
			}
			if (items.size() > originalItemsSize) {
				items.resize(originalItemsSize);
			}

			(void)g_configManager().setConfigFileLua(originalConfigFile);
			std::filesystem::current_path(originalWorkingDirectory);
			if (originalConfigExists) {
				EXPECT_TRUE(g_configManager().reload());
				EXPECT_TRUE(g_vocations().reload());
			}
		}

		static void initializePlayer(const std::shared_ptr<Player> &player) {
			player->setGroup(std::make_shared<Group>());
			EXPECT_TRUE(player->setVocation(1));
		}

		inline static size_t originalItemsSize = 0;
		inline static std::filesystem::path originalWorkingDirectory;
		inline static std::string originalConfigFile;
		inline static bool originalConfigExists = false;
		inline static std::optional<ItemType> originalWeapon;
		inline static std::optional<ItemType> originalShield;
		inline static std::optional<ItemType> originalSelectionWeapon;
	};
}

TEST(WeaponProficiencyLifecycleTest, DerivedDamageDoesNotApplyElementalPierce) {
	auto attacker = std::make_shared<Player>();
	auto attackerGroup = std::make_shared<Group>();
	attackerGroup->flags[Groups::getFlagNumber(PlayerFlags_t::NotGainInFight)] = true;
	attacker->setGroup(attackerGroup);

	auto target = std::make_shared<Monster>(std::make_shared<MonsterType>("elemental pierce target"));
	target->setAbsorbPercent(COMBAT_FIREDAMAGE, 50);
	attacker->weaponProficiency().addElementalPierce(COMBAT_FIREDAMAGE, 0.2);

	int32_t derivedDamage = 100;
	EXPECT_EQ(BLOCK_NONE, target->Creature::blockHit(attacker, COMBAT_FIREDAMAGE, derivedDamage, false, false, false, false));
	EXPECT_EQ(50, derivedDamage);

	int32_t directDamage = 100;
	EXPECT_EQ(BLOCK_NONE, target->Creature::blockHit(attacker, COMBAT_FIREDAMAGE, directDamage, false, false, false, true));
	EXPECT_EQ(60, directDamage);
}

TEST(WeaponProficiencyLifecycleTest, ElementalPierceKeepsAFractionOfTheResistance) {
	auto attacker = std::make_shared<Player>();
	auto attackerGroup = std::make_shared<Group>();
	attackerGroup->flags[Groups::getFlagNumber(PlayerFlags_t::NotGainInFight)] = true;
	attacker->setGroup(attackerGroup);

	auto target = std::make_shared<Monster>(std::make_shared<MonsterType>("fractional pierce target"));
	target->setAbsorbPercent(COMBAT_FIREDAMAGE, 1);
	attacker->weaponProficiency().addElementalPierce(COMBAT_FIREDAMAGE, 0.5);

	// Half of 1% is left, so 1000 damage loses 5.
	int32_t damage = 1000;
	EXPECT_EQ(BLOCK_NONE, target->Creature::blockHit(attacker, COMBAT_FIREDAMAGE, damage, false, false, false, true));
	EXPECT_EQ(995, damage);
}

TEST(WeaponProficiencyLifecycleTest, PerfectShotKeepsBonusesForEachRange) {
	Player player;
	player.weaponProficiency().setPerfectShotBonus(3, 11);
	player.weaponProficiency().setPerfectShotBonus(5, 29);
	player.weaponProficiency().setPerfectShotBonus(3, 7);

	EXPECT_EQ(18, player.getPerfectShotDamage(3, false));
	EXPECT_EQ(29, player.getPerfectShotDamage(5, false));
	EXPECT_EQ(0, player.getPerfectShotDamage(4, false));
}

TEST_F(WeaponProficiencyEquipmentLifecycleTest, KeepsRightHandWeaponActiveAlongsideShield) {
	auto rightHandedPlayer = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
	initializePlayer(rightHandedPlayer);
	const std::shared_ptr<Cylinder> rightHandedInventory = rightHandedPlayer;
	rightHandedInventory->internalAddThing(CONST_SLOT_RIGHT, std::make_shared<Item>(TEST_WEAPON_ID));
	rightHandedInventory->internalAddThing(CONST_SLOT_LEFT, std::make_shared<Item>(TEST_SHIELD_ID));

	EXPECT_EQ(TEST_WEAPON_ID, rightHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_WHEREEVER, false));
	EXPECT_EQ(TEST_WEAPON_ID, rightHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_LEFT, false));
	EXPECT_EQ(0, rightHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_RIGHT, false));

	auto leftHandedPlayer = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
	initializePlayer(leftHandedPlayer);
	const std::shared_ptr<Cylinder> leftHandedInventory = leftHandedPlayer;
	leftHandedInventory->internalAddThing(CONST_SLOT_LEFT, std::make_shared<Item>(TEST_WEAPON_ID));
	leftHandedInventory->internalAddThing(CONST_SLOT_RIGHT, std::make_shared<Item>(TEST_SHIELD_ID));

	EXPECT_EQ(TEST_WEAPON_ID, leftHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_WHEREEVER, false));
	EXPECT_EQ(TEST_WEAPON_ID, leftHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_RIGHT, false));
	EXPECT_EQ(0, leftHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_LEFT, false));
}

TEST_F(WeaponProficiencyEquipmentLifecycleTest, RefreshRestoresEquippedPerksBeforeStatePublication) {
	auto player = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
	initializePlayer(player);
	const std::shared_ptr<Cylinder> inventory = player;
	inventory->internalAddThing(CONST_SLOT_LEFT, std::make_shared<Item>(TEST_WEAPON_ID));

	ASSERT_TRUE(player->weaponProficiency().addExperience(std::numeric_limits<uint32_t>::max(), TEST_WEAPON_ID, false));
	player->weaponProficiency().setSelectedPerk(0, 0, TEST_WEAPON_ID);
	player->weaponProficiency().addSkillBonus(SKILL_SWORD, 99);
	ASSERT_EQ(99, player->weaponProficiency().getSkillBonus(SKILL_SWORD));

	EXPECT_EQ(TEST_WEAPON_ID, player->refreshEquippedWeaponProficiency(CONST_SLOT_WHEREEVER, false));
	EXPECT_EQ(1, player->weaponProficiency().getSkillBonus(SKILL_SWORD));
}

TEST_F(WeaponProficiencyEquipmentLifecycleTest, ReplacesPerksOnlyAfterValidatingTheCompleteSelection) {
	Player player;
	const auto firstLevelExperience = player.weaponProficiency().nextLevelExperience(TEST_SELECTION_WEAPON_ID);
	ASSERT_GT(firstLevelExperience, 0);
	ASSERT_TRUE(player.weaponProficiency().addExperience(firstLevelExperience, TEST_SELECTION_WEAPON_ID, false));
	player.weaponProficiency().setSelectedPerk(0, 0, TEST_SELECTION_WEAPON_ID);

	const auto expectOriginalSelection = [&player]() {
		const auto selectedPerks = player.weaponProficiency().getSelectedPerks(TEST_SELECTION_WEAPON_ID);
		ASSERT_EQ(1, selectedPerks.size());
		EXPECT_EQ(0, selectedPerks.front().level);
		EXPECT_EQ(0, selectedPerks.front().index);
	};
	expectOriginalSelection();

	const std::array<std::pair<uint8_t, uint8_t>, 2> tooManyPicks = { { { 0, 0 }, { 1, 0 } } };
	EXPECT_FALSE(player.weaponProficiency().replaceSelectedPerks(tooManyPicks, TEST_SELECTION_WEAPON_ID));
	expectOriginalSelection();

	const std::array<std::pair<uint8_t, uint8_t>, 1> lockedLevel = { { { 1, 0 } } };
	EXPECT_FALSE(player.weaponProficiency().replaceSelectedPerks(lockedLevel, TEST_SELECTION_WEAPON_ID));
	expectOriginalSelection();

	const std::array<std::pair<uint8_t, uint8_t>, 1> invalidIndex = { { { 0, 2 } } };
	EXPECT_FALSE(player.weaponProficiency().replaceSelectedPerks(invalidIndex, TEST_SELECTION_WEAPON_ID));
	expectOriginalSelection();

	const auto secondLevelExperience = player.weaponProficiency().nextLevelExperience(TEST_SELECTION_WEAPON_ID);
	ASSERT_GT(secondLevelExperience, 0);
	ASSERT_TRUE(player.weaponProficiency().addExperience(secondLevelExperience, TEST_SELECTION_WEAPON_ID, false));
	const std::array<std::pair<uint8_t, uint8_t>, 2> duplicateLevel = { { { 0, 0 }, { 0, 1 } } };
	EXPECT_FALSE(player.weaponProficiency().replaceSelectedPerks(duplicateLevel, TEST_SELECTION_WEAPON_ID));
	expectOriginalSelection();

	const std::array<std::pair<uint8_t, uint8_t>, 2> validReplacement = { { { 0, 1 }, { 1, 0 } } };
	ASSERT_TRUE(player.weaponProficiency().replaceSelectedPerks(validReplacement, TEST_SELECTION_WEAPON_ID));
	const auto selectedPerks = player.weaponProficiency().getSelectedPerks(TEST_SELECTION_WEAPON_ID);
	ASSERT_EQ(2, selectedPerks.size());
	EXPECT_EQ(0, selectedPerks[0].level);
	EXPECT_EQ(1, selectedPerks[0].index);
	EXPECT_EQ(1, selectedPerks[1].level);
	EXPECT_EQ(0, selectedPerks[1].index);
}
