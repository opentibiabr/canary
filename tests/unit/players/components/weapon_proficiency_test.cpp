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
#include "creatures/players/components/weapon_proficiency.hpp"
#include "creatures/players/components/weapon_proficiency_augments.hpp"
#include "creatures/players/components/weapon_proficiency_homing.hpp"
#include "kv/value_wrapper.hpp"

namespace {
	[[nodiscard]] CombatDamage makeProficiencyDamage(
		int32_t primaryValue,
		CombatType_t primaryType,
		int32_t secondaryValue = 0,
		CombatType_t secondaryType = COMBAT_NONE
	) {
		CombatDamage damage;
		damage.primary.value = primaryValue;
		damage.primary.type = primaryType;
		damage.secondary.value = secondaryValue;
		damage.secondary.type = secondaryType;
		return damage;
	}

	[[nodiscard]] nlohmann::json loadProficiencyCatalog() {
		const auto catalogPath = std::filesystem::path { TESTS_SOURCE_DIR } / "data/items/proficiencies.json";
		std::ifstream catalog(catalogPath);
		EXPECT_TRUE(catalog.is_open()) << catalogPath;
		if (!catalog.is_open()) {
			return {};
		}

		nlohmann::json proficiencies;
		catalog >> proficiencies;
		return proficiencies;
	}

	[[nodiscard]] const nlohmann::json* findProficiency(const nlohmann::json &catalog, uint16_t proficiencyId) {
		const auto it = std::ranges::find_if(catalog, [proficiencyId](const auto &proficiency) {
			return proficiency.at("ProficiencyId").template get<uint16_t>() == proficiencyId;
		});
		return it != catalog.end() ? std::addressof(*it) : nullptr;
	}

	[[nodiscard]] std::unordered_set<uint16_t> loadRegisteredCombatSpellIds() {
		const auto scriptsPath = std::filesystem::path { TESTS_SOURCE_DIR } / "data/scripts";
		const std::regex spellIdPattern(R"((?:spell|rune):id\(\s*(\d+)\s*\))");
		std::unordered_set<uint16_t> spellIds;
		for (const auto directory : { "spells", "runes" }) {
			for (const auto &entry : std::filesystem::recursive_directory_iterator(scriptsPath / directory)) {
				if (!entry.is_regular_file() || entry.path().extension() != ".lua") {
					continue;
				}

				std::ifstream input(entry.path());
				const std::string script((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
				for (auto it = std::sregex_iterator(script.begin(), script.end(), spellIdPattern); it != std::sregex_iterator(); ++it) {
					spellIds.insert(static_cast<uint16_t>(std::stoul((*it)[1].str())));
				}
			}
		}
		return spellIds;
	}
}

TEST(WeaponProficiencyTest, GainOnHitRequiresOffensiveDamage) {
	EXPECT_TRUE(WeaponProficiencyCombat::hasOffensiveDamage(makeProficiencyDamage(-100, COMBAT_PHYSICALDAMAGE)));
	EXPECT_TRUE(WeaponProficiencyCombat::hasOffensiveDamage(makeProficiencyDamage(0, COMBAT_NONE, -50, COMBAT_FIREDAMAGE)));
	EXPECT_FALSE(WeaponProficiencyCombat::hasOffensiveDamage(makeProficiencyDamage(100, COMBAT_HEALING)));
	EXPECT_FALSE(WeaponProficiencyCombat::hasOffensiveDamage(makeProficiencyDamage(0, COMBAT_PHYSICALDAMAGE)));
	EXPECT_FALSE(WeaponProficiencyCombat::hasOffensiveDamage(makeProficiencyDamage(50, COMBAT_FIREDAMAGE)));
}

TEST(WeaponProficiencyTest, ElementalCriticalRequiresAnOffensiveSpellOrRuneComponent) {
	Player player;
	player.weaponProficiency().addElementCritical(COMBAT_FIREDAMAGE, {
																		 .chance = 0.02,
																		 .damage = 0.03,
																	 });

	auto autoAttack = makeProficiencyDamage(-100, COMBAT_FIREDAMAGE);
	player.weaponProficiency().applyElementCritical(autoAttack);
	EXPECT_EQ(autoAttack.criticalChance, 0);
	EXPECT_EQ(autoAttack.criticalDamage, 0);

	auto instant = makeProficiencyDamage(-100, COMBAT_FIREDAMAGE);
	instant.instantSpellName = "test instant";
	player.weaponProficiency().applyElementCritical(instant);
	EXPECT_EQ(instant.criticalChance, 200);
	EXPECT_EQ(instant.criticalDamage, 300);

	auto secondaryOnly = makeProficiencyDamage(0, COMBAT_NONE, -100, COMBAT_FIREDAMAGE);
	secondaryOnly.instantSpellName = "test secondary instant";
	player.weaponProficiency().applyElementCritical(secondaryOnly);
	EXPECT_EQ(secondaryOnly.criticalChance, 200);
	EXPECT_EQ(secondaryOnly.criticalDamage, 300);

	auto rune = makeProficiencyDamage(-100, COMBAT_FIREDAMAGE);
	rune.runeSpellName = "test rune";
	player.weaponProficiency().applyElementCritical(rune);
	EXPECT_EQ(rune.criticalChance, 200);
	EXPECT_EQ(rune.criticalDamage, 300);

	auto healing = makeProficiencyDamage(100, COMBAT_HEALING);
	healing.instantSpellName = "test healing";
	player.weaponProficiency().applyElementCritical(healing);
	EXPECT_EQ(healing.criticalChance, 0);
	EXPECT_EQ(healing.criticalDamage, 0);
}

TEST(WeaponProficiencyTest, DamageBonusesOnlyModifyOffensiveComponents) {
	auto damage = makeProficiencyDamage(-100, COMBAT_PHYSICALDAMAGE, -200, COMBAT_FIREDAMAGE);
	WeaponProficiencyCombat::applyOffensiveBonus(damage, 0.035);
	EXPECT_EQ(damage.primary.value, -103);
	EXPECT_EQ(damage.secondary.value, -207);

	auto healing = makeProficiencyDamage(100, COMBAT_HEALING, 200, COMBAT_HEALING);
	WeaponProficiencyCombat::applyOffensiveBonus(healing, 0.50);
	EXPECT_EQ(healing.primary.value, 100);
	EXPECT_EQ(healing.secondary.value, 200);

	auto nonDamage = makeProficiencyDamage(100, COMBAT_PHYSICALDAMAGE, 0, COMBAT_FIREDAMAGE);
	WeaponProficiencyCombat::applyOffensiveBonus(nonDamage, 0.50);
	EXPECT_EQ(nonDamage.primary.value, 100);
	EXPECT_EQ(nonDamage.secondary.value, 0);
}

TEST(WeaponProficiencyTest, PowerfulFoeUsesExactMonsterClassification) {
	using enum ForgeClassifications_t;

	EXPECT_FALSE(WeaponProficiencyCombat::isPowerfulFoe(false, FORGE_NORMAL_MONSTER));
	EXPECT_TRUE(WeaponProficiencyCombat::isPowerfulFoe(false, FORGE_INFLUENCED_MONSTER));
	EXPECT_TRUE(WeaponProficiencyCombat::isPowerfulFoe(false, FORGE_FIENDISH_MONSTER));
	EXPECT_TRUE(WeaponProficiencyCombat::isPowerfulFoe(true, FORGE_NORMAL_MONSTER));
}

TEST(WeaponProficiencyTest, RuneSpellAugmentUsesItsRegisteredSpellId) {
	Player player;
	WeaponProficiencySpells::Bonus bonus;
	bonus.increase.criticalChance = 0.025;
	player.weaponProficiency().addSpellBonus(21, bonus);

	CombatDamage damage;
	player.weaponProficiency().applySpellAugment(damage, 21);
	EXPECT_EQ(damage.criticalChance, 250);
}

TEST(WeaponProficiencyTest, FinalUnlockedLevelReportsAnAvailableUpgrade) {
	const std::vector<uint32_t> thresholds = { 100, 200, 300 };
	std::vector<ProficiencyPerk> selectedPerks;

	EXPECT_FALSE(WeaponProficiencyProgression::hasUpgradeAvailable(99, thresholds, 3, selectedPerks));
	EXPECT_TRUE(WeaponProficiencyProgression::hasUpgradeAvailable(100, thresholds, 3, selectedPerks));

	ProficiencyPerk firstLevel;
	firstLevel.level = 0;
	selectedPerks.push_back(firstLevel);
	EXPECT_FALSE(WeaponProficiencyProgression::hasUpgradeAvailable(199, thresholds, 3, selectedPerks));
	EXPECT_TRUE(WeaponProficiencyProgression::hasUpgradeAvailable(200, thresholds, 3, selectedPerks));

	ProficiencyPerk secondLevel;
	secondLevel.level = 1;
	selectedPerks.push_back(secondLevel);
	EXPECT_TRUE(WeaponProficiencyProgression::hasUpgradeAvailable(300, thresholds, 3, selectedPerks));
	EXPECT_FALSE(WeaponProficiencyProgression::hasUpgradeAvailable(300, thresholds, 2, selectedPerks));

	ProficiencyPerk finalLevel;
	finalLevel.level = 2;
	selectedPerks.push_back(finalLevel);
	EXPECT_FALSE(WeaponProficiencyProgression::hasUpgradeAvailable(300, thresholds, 3, selectedPerks));
}

TEST(WeaponProficiencyTest, SpellBaseAugmentsPreserveFractionalValues) {
	Player player;
	WeaponProficiencySpells::Bonus bonus;
	bonus.increase.damage = 0.035;
	bonus.increase.heal = 0.065;
	player.weaponProficiency().addSpellBonus(100, bonus);

	auto damage = makeProficiencyDamage(-100, COMBAT_PHYSICALDAMAGE, -200, COMBAT_FIREDAMAGE);
	player.weaponProficiency().applySpellAugment(damage, 100);
	EXPECT_EQ(damage.primary.value, -103);
	EXPECT_EQ(damage.secondary.value, -207);
	EXPECT_EQ(damage.damageMultiplier, 0);

	auto healing = makeProficiencyDamage(100, COMBAT_HEALING, 200, COMBAT_HEALING);
	player.weaponProficiency().applySpellAugment(healing, 100);
	EXPECT_EQ(healing.primary.value, 106);
	EXPECT_EQ(healing.secondary.value, 200);
	EXPECT_EQ(healing.healingMultiplier, 0);

	auto unrelated = makeProficiencyDamage(-100, COMBAT_PHYSICALDAMAGE);
	player.weaponProficiency().applySpellAugment(unrelated, 101);
	EXPECT_EQ(unrelated.primary.value, -100);
}

TEST(WeaponProficiencyTest, SpellBaseAugmentsLeaveOutTheLevelPart) {
	Player player;
	player.setLevel(500);
	ASSERT_EQ(player.calculateFlatDamageHealing(), 100);

	WeaponProficiencySpells::Bonus bonus;
	bonus.increase.damage = 0.0355;
	bonus.increase.heal = 0.0655;
	player.weaponProficiency().addSpellBonus(100, bonus);

	auto damage = makeProficiencyDamage(-1100, COMBAT_PHYSICALDAMAGE);
	player.weaponProficiency().applySpellAugment(damage, 100);
	EXPECT_EQ(damage.primary.value, -1135);

	auto healing = makeProficiencyDamage(1100, COMBAT_HEALING);
	player.weaponProficiency().applySpellAugment(healing, 100);
	EXPECT_EQ(healing.primary.value, 1165);
}

TEST(WeaponProficiencyTest, AugmentValuesPreserveOfficialSignsAndUnits) {
	using enum WeaponProficiencyAugments::Type;

	EXPECT_TRUE(WeaponProficiencyAugments::isSupported(static_cast<uint8_t>(DAMAGE)));
	EXPECT_TRUE(WeaponProficiencyAugments::isSupported(static_cast<uint8_t>(HEAL)));
	EXPECT_TRUE(WeaponProficiencyAugments::isSupported(static_cast<uint8_t>(COOLDOWN)));
	EXPECT_TRUE(WeaponProficiencyAugments::isSupported(static_cast<uint8_t>(LIFE_LEECH)));
	EXPECT_TRUE(WeaponProficiencyAugments::isSupported(static_cast<uint8_t>(MANA_LEECH)));
	EXPECT_TRUE(WeaponProficiencyAugments::isSupported(static_cast<uint8_t>(CRITICAL_DAMAGE)));
	EXPECT_TRUE(WeaponProficiencyAugments::isSupported(static_cast<uint8_t>(CRITICAL_CHANCE)));
	EXPECT_FALSE(WeaponProficiencyAugments::isSupported(0));
	EXPECT_FALSE(WeaponProficiencyAugments::isSupported(1));
	EXPECT_FALSE(WeaponProficiencyAugments::isSupported(18));

	EXPECT_TRUE(WeaponProficiencyAugments::isValidPerkValue(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(COOLDOWN), -6.0));
	EXPECT_TRUE(WeaponProficiencyAugments::isValidPerkValue(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(COOLDOWN), 0.0));
	EXPECT_FALSE(WeaponProficiencyAugments::isValidPerkValue(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(COOLDOWN), 6.0));
	EXPECT_TRUE(WeaponProficiencyAugments::isValidPerkValue(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(DAMAGE), 0.1));
	EXPECT_FALSE(WeaponProficiencyAugments::isValidPerkValue(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(DAMAGE), -0.1));
	EXPECT_FALSE(WeaponProficiencyAugments::isValidPerkValue(
		WeaponProficiencyBonus_t::SPELL_AUGMENT,
		static_cast<uint8_t>(DAMAGE),
		std::numeric_limits<double>::infinity()
	));
	EXPECT_TRUE(WeaponProficiencyAugments::isValidCatalogPerk(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(COOLDOWN), 158, -30.0));
	EXPECT_FALSE(WeaponProficiencyAugments::isValidCatalogPerk(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(COOLDOWN), 158, 30.0));
	EXPECT_FALSE(WeaponProficiencyAugments::isValidCatalogPerk(WeaponProficiencyBonus_t::SPELL_AUGMENT, 1, 158, 0.1));
	EXPECT_FALSE(WeaponProficiencyAugments::isValidCatalogPerk(WeaponProficiencyBonus_t::SPELL_AUGMENT, static_cast<uint8_t>(DAMAGE), 0, 0.1));

	EXPECT_EQ(WeaponProficiencyAugments::cooldownSecondsToMilliseconds(-6.0), 6'000);
	EXPECT_EQ(WeaponProficiencyAugments::cooldownSecondsToMilliseconds(-3'600.0), 3'600'000);
	EXPECT_EQ(WeaponProficiencyAugments::cooldownSecondsToMilliseconds(6.0), 0);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToModifier(0.50), 5'000);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToModifier(0.07), 700);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToModifier(0.01), 100);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToPercentagePoints(0.01), 1);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToPercentagePoints(0.02), 2);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToPercentagePoints(1.0), 100);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToPercentagePoints(0.0), 0);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToPercentagePoints(-0.01), 0);
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToModifier(std::numeric_limits<double>::max()), std::numeric_limits<int32_t>::max());
	EXPECT_EQ(WeaponProficiencyAugments::scaleFractionToPercentagePoints(std::numeric_limits<double>::max()), std::numeric_limits<int32_t>::max());
	EXPECT_EQ(WeaponProficiencyAugments::cooldownSecondsToMilliseconds(-std::numeric_limits<double>::max()), std::numeric_limits<int32_t>::max());
}

TEST(WeaponProficiencyTest, CatalogUsesOnlySupportedRuntimeAugments) {
	const auto proficiencies = loadProficiencyCatalog();
	ASSERT_TRUE(proficiencies.is_array());

	for (const auto &proficiency : proficiencies) {
		for (const auto &level : proficiency.at("Levels")) {
			for (const auto &perk : level.at("Perks")) {
				const auto perkType = perk.at("Type").get<WeaponProficiencyBonus_t>();
				const auto augmentType = perk.value("AugmentType", static_cast<uint8_t>(0));
				const auto value = perkType == WeaponProficiencyBonus_t::HOMING_MISSILE ? 0.0 : perk.at("Value").get<double>();
				EXPECT_TRUE(WeaponProficiencyAugments::isValidCatalogPerk(
					perkType,
					augmentType,
					perk.value("SpellId", static_cast<uint16_t>(0)),
					value
				))
					<< proficiency.at("ProficiencyId") << ":" << perk;

				if (perkType == WeaponProficiencyBonus_t::SPELL_AUGMENT) {
					EXPECT_TRUE(WeaponProficiencyAugments::isSupported(augmentType))
						<< proficiency.at("ProficiencyId") << ":" << perk;
					EXPECT_GT(perk.value("SpellId", static_cast<uint16_t>(0)), 0)
						<< proficiency.at("ProficiencyId") << ":" << perk;
				} else if (perkType == WeaponProficiencyBonus_t::WEAPON_PROFICIENCY_BESTIARY) {
					EXPECT_GT(perk.value("BestiaryId", static_cast<uint16_t>(0)), 0)
						<< proficiency.at("ProficiencyId") << ":" << perk;
					EXPECT_FALSE(perk.value("BestiaryName", std::string {}).empty())
						<< proficiency.at("ProficiencyId") << ":" << perk;
				}
			}
		}
	}
}

TEST(WeaponProficiencyTest, CatalogReferencesOnlyRegisteredCombatSpells) {
	const auto proficiencies = loadProficiencyCatalog();
	ASSERT_TRUE(proficiencies.is_array());
	const auto registeredSpellIds = loadRegisteredCombatSpellIds();

	for (const auto &proficiency : proficiencies) {
		for (const auto &level : proficiency.at("Levels")) {
			for (const auto &perk : level.at("Perks")) {
				if (perk.at("Type").get<WeaponProficiencyBonus_t>() != WeaponProficiencyBonus_t::SPELL_AUGMENT) {
					continue;
				}

				const auto spellId = perk.at("SpellId").get<uint16_t>();
				EXPECT_TRUE(registeredSpellIds.contains(spellId))
					<< "untracked proficiency spell ID " << spellId;
			}
		}
	}
}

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
	const auto proficiencies = loadProficiencyCatalog();
	ASSERT_TRUE(proficiencies.is_array());
	const std::unordered_set<uint16_t> supportedElementIds = { 8, 16, 32, 64, 128, 256 };

	size_t homingMissileCount = 0;
	for (const auto &proficiency : proficiencies) {
		for (const auto &level : proficiency.at("Levels")) {
			for (const auto &perk : level.at("Perks")) {
				if (perk.value("Type", -1) != static_cast<int32_t>(WeaponProficiencyBonus_t::HOMING_MISSILE)) {
					continue;
				}

				++homingMissileCount;
				EXPECT_EQ(perk.value("Range", 0), 7);
				EXPECT_TRUE(supportedElementIds.contains(perk.value("ElementId", static_cast<uint16_t>(0))));
				EXPECT_GT(perk.value("MissileId", 0), 0);
				EXPECT_GT(perk.value("Multiplier", 0.0), 0.0);
				EXPECT_GT(perk.value("Probability", 0.0), 0.0);
				EXPECT_LE(perk.value("Probability", 0.0), 1.0);
			}
		}
	}

	EXPECT_EQ(homingMissileCount, 22);
}

TEST(WeaponProficiencyTest, CatalogProvidesTheComplete1530ProfileSet) {
	const auto proficiencies = loadProficiencyCatalog();
	ASSERT_TRUE(proficiencies.is_array());
	ASSERT_EQ(proficiencies.size(), 443);

	std::unordered_set<uint16_t> proficiencyIds;
	std::unordered_set<uint8_t> perkTypes;
	for (const auto &proficiency : proficiencies) {
		EXPECT_TRUE(proficiencyIds.insert(proficiency.at("ProficiencyId").get<uint16_t>()).second);
		for (const auto &level : proficiency.at("Levels")) {
			for (const auto &perk : level.at("Perks")) {
				const auto perkType = perk.at("Type").get<uint8_t>();
				EXPECT_LE(perkType, static_cast<uint8_t>(WeaponProficiencyBonus_t::HOMING_MISSILE));
				perkTypes.insert(perkType);
			}
		}
	}

	EXPECT_EQ(proficiencyIds.size(), proficiencies.size());
	EXPECT_EQ(perkTypes.size(), static_cast<size_t>(WeaponProficiencyBonus_t::HOMING_MISSILE) + 1);
}

TEST(WeaponProficiencyTest, CatalogKeepsVersionSensitive1530Adjustments) {
	const auto proficiencies = loadProficiencyCatalog();
	ASSERT_TRUE(proficiencies.is_array());

	const std::unordered_map<uint16_t, uint8_t> expectedVersions = {
		{ 6, 7 },
		{ 8, 7 },
		{ 9, 6 },
		{ 10, 5 },
		{ 11, 5 },
		{ 12, 5 },
		{ 17, 5 },
		{ 18, 5 },
		{ 19, 5 },
		{ 20, 5 },
		{ 21, 5 },
		{ 22, 5 },
		{ 134, 5 },
		{ 135, 5 },
		{ 136, 5 },
		{ 139, 5 },
		{ 140, 5 },
		{ 141, 5 },
		{ 144, 5 },
		{ 145, 6 },
		{ 146, 6 },
		{ 238, 3 },
		{ 308, 3 },
		{ 349, 4 },
		{ 407, 2 },
		{ 457, 12 },
		{ 458, 6 },
		{ 459, 6 },
	};
	for (const auto &[proficiencyId, version] : expectedVersions) {
		const auto* proficiency = findProficiency(proficiencies, proficiencyId);
		ASSERT_NE(proficiency, nullptr) << proficiencyId;
		EXPECT_EQ(proficiency->at("Version").get<uint8_t>(), version) << proficiencyId;
	}

	const auto* sanguineSword = findProficiency(proficiencies, 6);
	ASSERT_NE(sanguineSword, nullptr);
	EXPECT_DOUBLE_EQ(sanguineSword->at("Levels").at(5).at("Perks").at(1).at("Value").get<double>(), 10.0);

	const auto* cobraClub = findProficiency(proficiencies, 134);
	ASSERT_NE(cobraClub, nullptr);
	EXPECT_DOUBLE_EQ(cobraClub->at("Levels").at(3).at("Perks").at(2).at("Value").get<double>(), 0.2);

	const auto* falconClub = findProficiency(proficiencies, 144);
	ASSERT_NE(falconClub, nullptr);
	EXPECT_DOUBLE_EQ(falconClub->at("Levels").at(3).at("Perks").at(2).at("Value").get<double>(), 0.28);

	const auto* avenger = findProficiency(proficiencies, 308);
	ASSERT_NE(avenger, nullptr);
	EXPECT_DOUBLE_EQ(avenger->at("Levels").at(1).at("Perks").at(0).at("Value").get<double>(), 2.0);

	const auto* phantasmalAxe = findProficiency(proficiencies, 349);
	ASSERT_NE(phantasmalAxe, nullptr);
	EXPECT_DOUBLE_EQ(phantasmalAxe->at("Levels").at(3).at("Perks").at(0).at("Value").get<double>(), 0.16);

	for (const uint16_t cryptWeaponId : { 457, 458, 459 }) {
		const auto* cryptWeapon = findProficiency(proficiencies, cryptWeaponId);
		ASSERT_NE(cryptWeapon, nullptr);
		EXPECT_DOUBLE_EQ(cryptWeapon->at("Levels").at(5).at("Perks").at(0).at("Value").get<double>(), 7.0);
	}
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
		const auto perkType = perk.at("Type").get<WeaponProficiencyBonus_t>();
		const auto augmentType = perk.value("AugmentType", static_cast<uint8_t>(0));
		EXPECT_TRUE(WeaponProficiencyAugments::isValidPerkValue(perkType, augmentType, perk.at("MinimumValue").get<double>()));
		EXPECT_TRUE(WeaponProficiencyAugments::isValidPerkValue(perkType, augmentType, perk.at("MaximumValue").get<double>()));
		if (perkType == WeaponProficiencyBonus_t::SPELL_AUGMENT) {
			EXPECT_TRUE(WeaponProficiencyAugments::isSupported(augmentType));
			EXPECT_GT(perk.value("SpellId", static_cast<uint16_t>(0)), 0);
		}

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
