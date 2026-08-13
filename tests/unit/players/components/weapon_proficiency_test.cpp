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
#include "creatures/players/player.hpp"
#include "creatures/players/components/weapon_proficiency_homing.hpp"
#include "kv/value_wrapper.hpp"

TEST(WeaponProficiencyTest, HomingMissilePerkKeepsOfficialTypeAndFields) {
	static_assert(static_cast<uint8_t>(WeaponProficiencyBonus_t::HOMING_MISSILE) == 32);

	Player player;
	ProficiencyPerk perk;
	perk.type = WeaponProficiencyBonus_t::HOMING_MISSILE;
	perk.element = COMBAT_HOLYDAMAGE;
	perk.missileId = 74;
	perk.multiplier = 2.0;
	perk.probability = 0.01;
	perk.range = 7;

	const auto serialized = player.weaponProficiency().serializePerk(perk);
	const auto deserialized = WeaponProficiency::deserializePerk(serialized);

	EXPECT_EQ(deserialized.type, WeaponProficiencyBonus_t::HOMING_MISSILE);
	EXPECT_EQ(deserialized.element, COMBAT_HOLYDAMAGE);
	EXPECT_EQ(deserialized.missileId, 74);
	EXPECT_DOUBLE_EQ(deserialized.multiplier, 2.0);
	EXPECT_DOUBLE_EQ(deserialized.probability, 0.01);
	EXPECT_EQ(deserialized.range, 7);
}

TEST(WeaponProficiencyTest, HomingMissileCatalogProvidesCompleteRuntimeData) {
	const auto catalogPath = std::filesystem::path { TESTS_SOURCE_DIR } / "data/items/proficiencies.json";
	std::ifstream catalog(catalogPath);
	ASSERT_TRUE(catalog.is_open()) << catalogPath;

	nlohmann::json proficiencies;
	ASSERT_NO_THROW(catalog >> proficiencies);

	size_t homingMissileCount = 0;
	for (const auto &proficiency : proficiencies) {
		for (const auto &level : proficiency.at("Levels")) {
			for (const auto &perk : level.at("Perks")) {
				if (perk.value("Type", -1) != static_cast<int32_t>(WeaponProficiencyBonus_t::HOMING_MISSILE)) {
					continue;
				}

				++homingMissileCount;
				EXPECT_EQ(perk.value("Range", 0), 7);
				EXPECT_GT(perk.value("ElementId", 0), 0);
				EXPECT_GT(perk.value("MissileId", 0), 0);
				EXPECT_GT(perk.value("Multiplier", 0.0), 0.0);
				EXPECT_GT(perk.value("Probability", 0.0), 0.0);
			}
		}
	}

	EXPECT_EQ(homingMissileCount, 22);
}

TEST(WeaponProficiencyTest, HomingMissileOnlyTriggersForOffensiveInstantSpells) {
	EXPECT_TRUE(WeaponProficiencyHoming::isEligibleSpell(true, COMBAT_FIREDAMAGE, true, false));
	EXPECT_FALSE(WeaponProficiencyHoming::isEligibleSpell(false, COMBAT_FIREDAMAGE, true, false));
	EXPECT_FALSE(WeaponProficiencyHoming::isEligibleSpell(true, COMBAT_HEALING, true, false));
	EXPECT_FALSE(WeaponProficiencyHoming::isEligibleSpell(true, COMBAT_MANADRAIN, true, false));
	EXPECT_FALSE(WeaponProficiencyHoming::isEligibleSpell(true, COMBAT_FIREDAMAGE, false, false));
	EXPECT_FALSE(WeaponProficiencyHoming::isEligibleSpell(true, COMBAT_FIREDAMAGE, true, true));
}

TEST(WeaponProficiencyTest, HomingMissileProbabilityUsesExactBoundaries) {
	EXPECT_EQ(WeaponProficiencyHoming::chanceThreshold(0.01), 10'000);
	EXPECT_TRUE(WeaponProficiencyHoming::shouldTrigger(0.01, 10'000));
	EXPECT_FALSE(WeaponProficiencyHoming::shouldTrigger(0.01, 10'001));
	EXPECT_FALSE(WeaponProficiencyHoming::shouldTrigger(0.01, 0));
	EXPECT_TRUE(WeaponProficiencyHoming::shouldTrigger(1.0, WeaponProficiencyHoming::ROLL_SCALE));
}

TEST(WeaponProficiencyTest, HomingMissileDamageScalesWithPlayerLevel) {
	EXPECT_EQ(WeaponProficiencyHoming::calculateDamage(1'000, 2.0), -2'000);
	EXPECT_EQ(WeaponProficiencyHoming::calculateDamage(1'000, 3.0), -3'000);
	EXPECT_EQ(WeaponProficiencyHoming::calculateDamage(0, 3.0), 0);
	EXPECT_EQ(WeaponProficiencyHoming::calculateDamage(1'000, 0.0), 0);
}

TEST(WeaponProficiencyTest, HomingMissilePoolExcludesOnlyProvenOriginalTarget) {
	EXPECT_FALSE(WeaponProficiencyHoming::isAlternativeTarget(77, 77));
	EXPECT_TRUE(WeaponProficiencyHoming::isAlternativeTarget(78, 77));
	EXPECT_TRUE(WeaponProficiencyHoming::isAlternativeTarget(77, 0));
}

TEST(WeaponProficiencyTest, MultiCombatInstantSpellSharesOneHomingRollToken) {
	const auto spellPath = std::filesystem::path { TESTS_SOURCE_DIR } / "data/scripts/spells/attack/sweeping_takedown.lua";
	std::ifstream spellFile(spellPath);
	ASSERT_TRUE(spellFile.is_open()) << spellPath;
	const std::string spellSource {
		std::istreambuf_iterator<char> { spellFile },
		std::istreambuf_iterator<char> {},
	};
	ASSERT_NE(spellSource.find("combatInner:execute(creature, var)"), std::string::npos);
	ASSERT_NE(spellSource.find("combatOuter:execute(creature, var)"), std::string::npos);

	Player player;
	const auto castToken = player.beginInstantSpellCast(501);
	const auto originalTargetId = player.consumeHomingMissileRoll(castToken);
	ASSERT_TRUE(originalTargetId.has_value());
	EXPECT_EQ(*originalTargetId, 501);
	EXPECT_FALSE(player.consumeHomingMissileRoll(castToken));
}

TEST(WeaponProficiencyTest, IndependentInstantSpellCastsKeepDistinctHomingRollTokens) {
	Player player;
	const auto firstCastToken = player.beginInstantSpellCast(101);
	const auto secondCastToken = player.beginInstantSpellCast(202);
	EXPECT_NE(secondCastToken, firstCastToken);

	// Independent casts may resolve out of order when one schedules its combat.
	const auto secondTargetId = player.consumeHomingMissileRoll(secondCastToken);
	ASSERT_TRUE(secondTargetId.has_value());
	EXPECT_EQ(*secondTargetId, 202);
	const auto firstTargetId = player.consumeHomingMissileRoll(firstCastToken);
	ASSERT_TRUE(firstTargetId.has_value());
	EXPECT_EQ(*firstTargetId, 101);
	EXPECT_FALSE(player.consumeHomingMissileRoll(secondCastToken));
	EXPECT_FALSE(player.consumeHomingMissileRoll(firstCastToken));
}

TEST(WeaponProficiencyTest, DelayedOnlyInstantSpellPreservesItsHomingRollToken) {
	const auto spellPath = std::filesystem::path { TESTS_SOURCE_DIR } / "data/scripts/spells/attack/divine_grenade.lua";
	std::ifstream spellFile(spellPath);
	ASSERT_TRUE(spellFile.is_open()) << spellPath;
	const std::string spellSource {
		std::istreambuf_iterator<char> { spellFile },
		std::istreambuf_iterator<char> {},
	};
	ASSERT_NE(spellSource.find("var.instantSpellCastToken = instantSpellCastToken"), std::string::npos);
	ASSERT_NE(spellSource.find("addEvent(explodeGrenade, 3000, position, creature:getId(), var.instantSpellCastToken)"), std::string::npos);

	Player player;
	const auto castToken = player.beginInstantSpellCast(303);
	const auto originalTargetId = player.consumeHomingMissileRoll(castToken);
	ASSERT_TRUE(originalTargetId.has_value());
	EXPECT_EQ(*originalTargetId, 303);
	EXPECT_FALSE(player.consumeHomingMissileRoll(castToken));
}

TEST(WeaponProficiencyTest, GroundCastKeepsNoUnprovenOriginalTarget) {
	Player player;
	const auto castToken = player.beginInstantSpellCast();
	const auto originalTargetId = player.consumeHomingMissileRoll(castToken);
	ASSERT_TRUE(originalTargetId.has_value());
	EXPECT_EQ(*originalTargetId, 0);
}

class WeaponProficiencyShapingTest : public ::testing::Test {
protected:
	static void SetUpTestSuite() {
		originalWorkingDirectory = std::filesystem::current_path();
		std::filesystem::current_path(std::filesystem::path { TESTS_SOURCE_DIR });
		originalConfigFile = g_configManager().getConfigFileLua();
		const auto originalConfigPath = std::filesystem::path { originalConfigFile };
		originalConfigExists = std::filesystem::exists(originalConfigPath.is_absolute() ? originalConfigPath : originalWorkingDirectory / originalConfigPath);
		(void)g_configManager().setConfigFileLua("config.lua.dist");
		ASSERT_TRUE(g_configManager().reload());
		ASSERT_TRUE(WeaponProficiency::loadFromJson());
	}

	static void TearDownTestSuite() {
		(void)g_configManager().setConfigFileLua(originalConfigFile);
		std::filesystem::current_path(originalWorkingDirectory);
		if (originalConfigExists) {
			EXPECT_TRUE(g_configManager().reload());
		}
	}

	inline static std::filesystem::path originalWorkingDirectory;
	inline static std::string originalConfigFile;
	inline static bool originalConfigExists = false;
};

TEST_F(WeaponProficiencyShapingTest, ConfigurationUsesRealCatalogWithoutDuplicatingWeaponPerks) {
	const auto itemsPath = std::filesystem::path { TESTS_SOURCE_DIR } / "data/items";
	std::ifstream shapingFile(itemsPath / "weapon_proficiency_shaping.json");
	std::ifstream proficiencyFile(itemsPath / "proficiencies.json");
	ASSERT_TRUE(shapingFile.is_open());
	ASSERT_TRUE(proficiencyFile.is_open());

	nlohmann::json shaping;
	nlohmann::json proficiencies;
	ASSERT_NO_THROW(shapingFile >> shaping);
	ASSERT_NO_THROW(proficiencyFile >> proficiencies);

	EXPECT_EQ(shaping.at("Version"), 1);
	EXPECT_EQ(shaping.at("Perks").size(), 184);
	EXPECT_EQ(shaping.at("Rules").at("MaxShapedPerks"), 2);
	EXPECT_EQ(shaping.at("Rules").at("MaxRank"), 10);
	EXPECT_FALSE(shaping.at("Rules").contains("MaximizeItemId"));

	std::unordered_map<uint16_t, std::string> bestiaryNames;
	size_t maximumProficiencyLevel = 0;
	for (const auto &proficiency : proficiencies) {
		maximumProficiencyLevel = std::max(maximumProficiencyLevel, proficiency.at("Levels").size());
		for (const auto &level : proficiency.at("Levels")) {
			for (const auto &perk : level.at("Perks")) {
				if (perk.value("Type", -1) != static_cast<int32_t>(WeaponProficiencyBonus_t::WEAPON_PROFICIENCY_BESTIARY)) {
					continue;
				}
				bestiaryNames.emplace(perk.at("BestiaryId").get<uint16_t>(), perk.at("BestiaryName").get<std::string>());
			}
		}
	}

	std::unordered_set<uint16_t> shapedBestiaryIds;
	for (const auto &perk : shaping.at("Perks")) {
		EXPECT_FALSE(perk.contains("BestiaryName"));
		if (perk.contains("BestiaryId")) {
			const auto bestiaryId = perk.at("BestiaryId").get<uint16_t>();
			EXPECT_TRUE(bestiaryNames.contains(bestiaryId));
			shapedBestiaryIds.insert(bestiaryId);
		}
	}
	EXPECT_EQ(shapedBestiaryIds.size(), 21);

	for (const char* profile : { "Crossbow", "Knight", "Standard" }) {
		EXPECT_GE(shaping.at("ExperienceProfiles").at(profile).size(), maximumProficiencyLevel);
	}
}

TEST_F(WeaponProficiencyShapingTest, ShapingPoolMatchesCurrentClientCatalog) {
	std::vector<uint16_t> allPerkIds;
	for (uint16_t vocationId = VOCATION_KNIGHT_CIP; vocationId <= VOCATION_MONK_CIP; ++vocationId) {
		auto perkIds = WeaponProficiency::getShapingPerkPool(vocationId);
		ASSERT_EQ(perkIds.size(), 64);
		allPerkIds.insert(allPerkIds.end(), perkIds.begin(), perkIds.end());

		std::ranges::sort(perkIds);
		const auto uniqueIds = std::ranges::unique(perkIds);
		EXPECT_EQ(std::ranges::distance(perkIds.begin(), uniqueIds.begin()), perkIds.size());
		EXPECT_TRUE(std::ranges::binary_search(perkIds, 251));
		EXPECT_TRUE(std::ranges::binary_search(perkIds, 323));

		const auto vocationBaseId = static_cast<uint16_t>(1 + (vocationId - VOCATION_KNIGHT_CIP) * 50);
		EXPECT_TRUE(std::ranges::binary_search(perkIds, vocationBaseId));
		EXPECT_TRUE(std::ranges::binary_search(perkIds, static_cast<uint16_t>(vocationBaseId + 45)));
	}

	std::ranges::sort(allPerkIds);
	const auto uniquePerkIds = std::ranges::unique(allPerkIds);
	EXPECT_EQ(std::ranges::distance(allPerkIds.begin(), uniquePerkIds.begin()), 184);
	EXPECT_TRUE(WeaponProficiency::getShapingPerkPool(VOCATION_NONE).empty());
}

TEST_F(WeaponProficiencyShapingTest, ShapedPerkDefinitionsUseDocumentedRankValues) {
	const auto bestiaryRankZero = WeaponProficiency::getShapedPerkDefinition(251, 0, SKILL_DISTANCE);
	ASSERT_TRUE(bestiaryRankZero.has_value());
	EXPECT_EQ(bestiaryRankZero->type, WeaponProficiencyBonus_t::WEAPON_PROFICIENCY_BESTIARY);
	EXPECT_EQ(bestiaryRankZero->bestiaryId, 1);
	EXPECT_EQ(bestiaryRankZero->bestiaryName, "Amphibic");
	EXPECT_DOUBLE_EQ(bestiaryRankZero->value, 0.005);

	const auto skillRankTen = WeaponProficiency::getShapedPerkDefinition(292, 10, SKILL_MAGLEVEL);
	ASSERT_TRUE(skillRankTen.has_value());
	EXPECT_EQ(skillRankTen->type, WeaponProficiencyBonus_t::SKILL_PERCENTAGE_SPELL_DAMAGE);
	EXPECT_EQ(skillRankTen->skillId, SKILL_MAGLEVEL);
	EXPECT_DOUBLE_EQ(skillRankTen->value, 0.08);

	const auto knightAugment = WeaponProficiency::getShapedPerkDefinition(1, 10, SKILL_SWORD);
	ASSERT_TRUE(knightAugment.has_value());
	EXPECT_EQ(knightAugment->type, WeaponProficiencyBonus_t::SPELL_AUGMENT);
	EXPECT_EQ(knightAugment->spellId, 80);
	EXPECT_EQ(knightAugment->augmentType, 17);
	EXPECT_DOUBLE_EQ(knightAugment->value, 0.03);

	EXPECT_FALSE(WeaponProficiency::getShapedPerkDefinition(999, 0, SKILL_FIST).has_value());
	EXPECT_FALSE(WeaponProficiency::getShapedPerkDefinition(251, 11, SKILL_FIST).has_value());
}

TEST_F(WeaponProficiencyShapingTest, ShapingCostsFollowOfficialProgression) {
	EXPECT_EQ(WeaponProficiency::getShapingSlotCost(0), 250);
	EXPECT_EQ(WeaponProficiency::getShapingSlotCost(1), 1000);
	EXPECT_EQ(WeaponProficiency::getShapingSlotCost(2), 0);

	uint32_t totalRefineCost = 0;
	for (uint8_t rank = 0; rank < 10; ++rank) {
		totalRefineCost += WeaponProficiency::getShapingRefineCost(rank);
	}
	EXPECT_EQ(totalRefineCost, 4625);
	EXPECT_EQ(WeaponProficiency::getShapingRefineCost(10), 0);
}
