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
#include "io/io_bosstiary.hpp"
#include "items/item.hpp"

namespace {
	class WeaponProficiencyKillLifecycleTest : public ::testing::Test {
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
			}
		}

		static std::shared_ptr<Player> makePlayer() {
			auto player = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
			const std::shared_ptr<Cylinder> inventory = player;
			inventory->internalAddThing(CONST_SLOT_LEFT, std::make_shared<Item>(TEST_WEAPON_ID));
			player->weaponProficiency().addStat(WeaponProficiencyBonus_t::LIFE_GAIN_ON_KILL, 25);
			player->changeHealth(-100, false);
			return player;
		}

		static std::shared_ptr<Monster> makeSoulPitMonster(uint8_t stack) {
			auto monsterType = std::make_shared<MonsterType>("weapon proficiency kill lifecycle test");
			monsterType->info.bestiaryStars = 4;
			auto monster = std::make_shared<Monster>(monsterType);
			monster->setSoulPitStack(stack);
			return monster;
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
	auto attacker = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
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

TEST(WeaponProficiencyLifecycleTest, PerfectShotKeepsBonusesForEachRange) {
	Player player;
	player.weaponProficiency().setPerfectShotBonus(3, 11);
	player.weaponProficiency().setPerfectShotBonus(5, 29);
	player.weaponProficiency().setPerfectShotBonus(3, 7);

	EXPECT_EQ(18, player.getPerfectShotDamage(3, false));
	EXPECT_EQ(29, player.getPerfectShotDamage(5, false));
	EXPECT_EQ(0, player.getPerfectShotDamage(4, false));
}

TEST(WeaponProficiencyLifecycleTest, KillExperienceKeepsBossAndBestiaryPathsExclusive) {
	Player player;
	const auto &proficiency = player.weaponProficiency();

	EXPECT_EQ(1500, proficiency.getMonsterKillExperience(false, BosstiaryRarity_t::BOSS_INVALID, 4, ForgeClassifications_t::FORGE_NORMAL_MONSTER, true));
	EXPECT_EQ(500, proficiency.getMonsterKillExperience(true, BosstiaryRarity_t::RARITY_BANE, 4, ForgeClassifications_t::FORGE_FIENDISH_MONSTER, false));
	EXPECT_EQ(0, proficiency.getMonsterKillExperience(true, BosstiaryRarity_t::BOSS_INVALID, 4, ForgeClassifications_t::FORGE_FIENDISH_MONSTER, false));

	EXPECT_EQ(165, proficiency.getMonsterKillExperience(false, BosstiaryRarity_t::BOSS_INVALID, 4, ForgeClassifications_t::FORGE_NORMAL_MONSTER, false));
	EXPECT_EQ(181, proficiency.getMonsterKillExperience(false, BosstiaryRarity_t::BOSS_INVALID, 4, ForgeClassifications_t::FORGE_INFLUENCED_MONSTER, false));
	EXPECT_EQ(412, proficiency.getMonsterKillExperience(false, BosstiaryRarity_t::BOSS_INVALID, 4, ForgeClassifications_t::FORGE_FIENDISH_MONSTER, false));
}

TEST_F(WeaponProficiencyKillLifecycleTest, AppliesKillRewardsOnlyToEligibleSoulPitBosses) {
	const auto eligiblePlayer = makePlayer();
	const auto eligibleMonster = makeSoulPitMonster(40);
	const auto eligibleHealth = eligiblePlayer->getHealth();
	eligiblePlayer->onKilledMonster(eligibleMonster);
	EXPECT_EQ(eligibleHealth + 25, eligiblePlayer->getHealth());
	EXPECT_GT(eligiblePlayer->weaponProficiency().getExperience(TEST_WEAPON_ID), 0);

	const auto nonBossPlayer = makePlayer();
	const auto nonBossMonster = makeSoulPitMonster(39);
	const auto nonBossHealth = nonBossPlayer->getHealth();
	nonBossPlayer->onKilledMonster(nonBossMonster);
	EXPECT_EQ(nonBossHealth, nonBossPlayer->getHealth());
	EXPECT_EQ(nonBossPlayer->weaponProficiency().getExperience(TEST_WEAPON_ID), 0);

	const auto practicePlayer = makePlayer();
	const auto practiceMonster = makeSoulPitMonster(40);
	practiceMonster->setBossDifficulty(0);
	const auto practiceHealth = practicePlayer->getHealth();
	practicePlayer->onKilledMonster(practiceMonster);
	EXPECT_EQ(practiceHealth, practicePlayer->getHealth());
	EXPECT_EQ(practicePlayer->weaponProficiency().getExperience(TEST_WEAPON_ID), 0);

	const auto summonedPlayer = makePlayer();
	const auto summonedMonster = makeSoulPitMonster(40);
	ASSERT_TRUE(summonedMonster->setMaster(summonedPlayer));
	const auto summonedHealth = summonedPlayer->getHealth();
	summonedPlayer->onKilledMonster(summonedMonster);
	EXPECT_EQ(summonedHealth, summonedPlayer->getHealth());
	EXPECT_EQ(summonedPlayer->weaponProficiency().getExperience(TEST_WEAPON_ID), 0);
}

TEST_F(WeaponProficiencyKillLifecycleTest, KeepsRightHandWeaponActiveAlongsideShield) {
	auto rightHandedPlayer = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
	const std::shared_ptr<Cylinder> rightHandedInventory = rightHandedPlayer;
	rightHandedInventory->internalAddThing(CONST_SLOT_RIGHT, std::make_shared<Item>(TEST_WEAPON_ID));
	rightHandedInventory->internalAddThing(CONST_SLOT_LEFT, std::make_shared<Item>(TEST_SHIELD_ID));

	EXPECT_EQ(TEST_WEAPON_ID, rightHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_WHEREEVER, false));
	EXPECT_EQ(TEST_WEAPON_ID, rightHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_LEFT, false));
	EXPECT_EQ(0, rightHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_RIGHT, false));

	auto leftHandedPlayer = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
	const std::shared_ptr<Cylinder> leftHandedInventory = leftHandedPlayer;
	leftHandedInventory->internalAddThing(CONST_SLOT_LEFT, std::make_shared<Item>(TEST_WEAPON_ID));
	leftHandedInventory->internalAddThing(CONST_SLOT_RIGHT, std::make_shared<Item>(TEST_SHIELD_ID));

	EXPECT_EQ(TEST_WEAPON_ID, leftHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_WHEREEVER, false));
	EXPECT_EQ(TEST_WEAPON_ID, leftHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_RIGHT, false));
	EXPECT_EQ(0, leftHandedPlayer->refreshEquippedWeaponProficiency(CONST_SLOT_LEFT, false));
}

TEST_F(WeaponProficiencyKillLifecycleTest, RefreshRestoresEquippedPerksBeforeStatePublication) {
	auto player = std::make_shared<Player>(std::shared_ptr<ProtocolGame> {});
	const std::shared_ptr<Cylinder> inventory = player;
	inventory->internalAddThing(CONST_SLOT_LEFT, std::make_shared<Item>(TEST_WEAPON_ID));

	ASSERT_TRUE(player->weaponProficiency().addExperience(std::numeric_limits<uint32_t>::max(), TEST_WEAPON_ID, false));
	player->weaponProficiency().setSelectedPerk(0, 0, TEST_WEAPON_ID);
	player->weaponProficiency().addSkillBonus(SKILL_SWORD, 99);
	ASSERT_EQ(99, player->weaponProficiency().getSkillBonus(SKILL_SWORD));

	EXPECT_EQ(TEST_WEAPON_ID, player->refreshEquippedWeaponProficiency(CONST_SLOT_WHEREEVER, false));
	EXPECT_EQ(1, player->weaponProficiency().getSkillBonus(SKILL_SWORD));
}

TEST_F(WeaponProficiencyKillLifecycleTest, ReplacesPerksOnlyAfterValidatingTheCompleteSelection) {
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
