/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "vocations_test_fixture.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cmath>
	#include <string_view>
	#include <vector>
#endif

class VocationReaderTest : public VocationsTest {
protected:
	// One vocation with id 1.
	[[nodiscard]] static VocationData readOne(const std::string &attributes, const std::string &children = {}) {
		auto vocations = read("<vocation id=\"1\" " + attributes + ">" + children + "</vocation>");
		EXPECT_EQ(vocations.size(), 1U);
		return vocations[1];
	}

	static void expectDefaults(const VocationFactors &factors) {
		for (const float factor : { factors.meleeDamage, factors.distanceDamage, factors.defense, factors.armor, factors.mitigation, factors.primaryShield, factors.secondaryShield, factors.pvpDamageReceived, factors.pvpDamageDealt }) {
			EXPECT_EQ(factor, 1.0f);
		}
	}
};

TEST_F(VocationReaderTest, UsesTheDefaultsOfWhatIsMissing) {
	const auto vocation = readOne("");

	EXPECT_EQ(vocation.name, "none");
	EXPECT_EQ(vocation.description, "");
	EXPECT_EQ(vocation.clientId, 0U);
	EXPECT_EQ(vocation.baseId, 0U);
	EXPECT_EQ(vocation.fromVocation, 0U);
	EXPECT_EQ(vocation.avatarLookType, 0U);
	EXPECT_FALSE(vocation.hasMagicShield);
	EXPECT_TRUE(vocation.canCombat);
	EXPECT_EQ(vocation.capacityGain, 5U);
	EXPECT_EQ(vocation.healthGain, 5U);
	EXPECT_EQ(vocation.manaGain, 5U);
	EXPECT_EQ(vocation.regeneration.healthTicks, 6U);
	EXPECT_EQ(vocation.regeneration.healthAmount, 1U);
	EXPECT_EQ(vocation.regeneration.manaTicks, 6U);
	EXPECT_EQ(vocation.regeneration.manaAmount, 1U);
	EXPECT_EQ(vocation.regeneration.soulTicks, 120000U);
	EXPECT_EQ(vocation.soulMax, 100U);
	EXPECT_EQ(vocation.attackSpeed, 1500U);
	EXPECT_EQ(vocation.baseSpeed, 110U);
	EXPECT_EQ(vocation.manaMultiplier, 4.0f);
	EXPECT_EQ(vocation.skillMultipliers, (std::array<float, vocationSkillCount> { 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 1.5f, 1.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));
	expectDefaults(vocation.factors);
	for (const auto &gemName : vocation.gemNames) {
		EXPECT_EQ(gemName, "");
	}
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationReaderTest, ReadsEveryAttribute) {
	EXPECT_EQ(readOne(R"(name="Test Name")").name, "Test Name");
	EXPECT_EQ(readOne(R"(description="a test")").description, "a test");
	EXPECT_EQ(readOne(R"(clientid="14")").clientId, 14U);
	EXPECT_EQ(readOne(R"(baseid="3")").baseId, 3U);
	EXPECT_EQ(readOne(R"(fromvoc="70000")").fromVocation, 70000U);
	EXPECT_EQ(readOne(R"(avatarlooktype="1595")").avatarLookType, 1595U);
	EXPECT_TRUE(readOne(R"(magicshield="1")").hasMagicShield);
	EXPECT_FALSE(readOne(R"(canCombat="0")").canCombat);
	EXPECT_EQ(readOne(R"(gaincap="25")").capacityGain, 25U);
	EXPECT_EQ(readOne(R"(gainhp="15")").healthGain, 15U);
	EXPECT_EQ(readOne(R"(gainmana="30")").manaGain, 30U);
	EXPECT_EQ(readOne(R"(gainhpticks="12000")").regeneration.healthTicks, 12000U);
	EXPECT_EQ(readOne(R"(gainhpamount="4")").regeneration.healthAmount, 4U);
	EXPECT_EQ(readOne(R"(gainmanaticks="3000")").regeneration.manaTicks, 3000U);
	EXPECT_EQ(readOne(R"(gainmanaamount="2")").regeneration.manaAmount, 2U);
	EXPECT_EQ(readOne(R"(gainsoulticks="15000")").regeneration.soulTicks, 15000U);
	EXPECT_EQ(readOne(R"(soulmax="200")").soulMax, 200U);
	EXPECT_EQ(readOne(R"(attackspeed="2000")").attackSpeed, 2000U);
	EXPECT_EQ(readOne(R"(basespeed="120")").baseSpeed, 120U);
	EXPECT_EQ(readOne(R"(manamultiplier="1.1")").manaMultiplier, 1.1f);
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationReaderTest, ReadsEveryFactor) {
	struct FactorCase {
		std::string_view element;
		std::string_view attribute;
		float VocationFactors::*factor = nullptr;
	};
	const std::vector<FactorCase> cases {
		{ "formula", "meleeDamage", &VocationFactors::meleeDamage },
		{ "formula", "distDamage", &VocationFactors::distanceDamage },
		{ "formula", "defense", &VocationFactors::defense },
		{ "formula", "armor", &VocationFactors::armor },
		{ "mitigation", "multiplier", &VocationFactors::mitigation },
		{ "mitigation", "primaryShield", &VocationFactors::primaryShield },
		{ "mitigation", "secondaryShield", &VocationFactors::secondaryShield },
		{ "pvp", "damageReceivedMultiplier", &VocationFactors::pvpDamageReceived },
		{ "pvp", "damageDealtMultiplier", &VocationFactors::pvpDamageDealt },
	};

	for (const auto &[element, attribute, factor] : cases) {
		auto factors = readOne("", fmt::format(R"(<{} {}="1.25" />)", element, attribute)).factors;
		EXPECT_EQ(factors.*factor, 1.25f) << attribute;
		// Nothing else changed.
		factors.*factor = 1.0f;
		expectDefaults(factors);
	}
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationReaderTest, ReadsSkillsAndGems) {
	const auto vocation = readOne("", R"(
		<skill id="1" multiplier="1.8" />
		<skill id="12" multiplier="1.2" />
		<gem quality="0" name="small gem" />
		<gem quality="1" name="old gem" />
		<gem quality="1" name="medium gem" />
		<gem quality="2" name="large gem" />
		<gem quality="3" name="impossible gem" />
	)");

	EXPECT_EQ(vocation.skillMultipliers[1], 1.8f);
	EXPECT_EQ(vocation.skillMultipliers[12], 1.2f);
	EXPECT_EQ(vocation.skillMultipliers[0], 1.5f);
	EXPECT_EQ(vocation.gemNames, (std::array<std::string, vocationGemCount> { "small gem", "medium gem", "large gem" }));
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationReaderTest, AGemWithoutQualityIsOfTheLowestOne) {
	EXPECT_EQ(readOne("", R"(<gem name="gem" />)").gemNames.front(), "gem");
	EXPECT_EQ(countLogs(), 1U);
}

TEST_F(VocationReaderTest, TheCaseOfTheChildrenDoesNotMatter) {
	const auto vocation = readOne("", R"(
		<SKILL id="0" multiplier="1.2" />
		<Gem quality="0" name="gem" />
		<Formula armor="2" />
		<miTIGation multiplier="3" />
		<PvP damageDealtMultiplier="4" />
		<unknown id="0" multiplier="9" armor="9" />
	)");

	EXPECT_EQ(vocation.skillMultipliers[0], 1.2f);
	EXPECT_EQ(vocation.gemNames[0], "gem");
	EXPECT_EQ(vocation.factors.armor, 2.0f);
	EXPECT_EQ(vocation.factors.mitigation, 3.0f);
	EXPECT_EQ(vocation.factors.pvpDamageDealt, 4.0f);
}

TEST_F(VocationReaderTest, TheCaseOfTheAttributesMatters) {
	const auto vocation = readOne(R"(Name="Other" cancombat="0")", R"(<formula Armor="2" />)");

	EXPECT_EQ(vocation.name, "none");
	EXPECT_TRUE(vocation.canCombat);
	EXPECT_EQ(vocation.factors.armor, 1.0f);
}

TEST_F(VocationReaderTest, EveryElementOfTheRootIsAVocation) {
	const auto vocations = read(R"(<!-- <vocation id="1" /> --><vocation id="2" /><other id="3" />)");

	EXPECT_EQ(vocations.size(), 2U);
	EXPECT_TRUE(vocations.contains(2));
	EXPECT_TRUE(vocations.contains(3));
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationReaderTest, ARootWithAnotherNameHasNoVocations) {
	pugi::xml_document document;
	ASSERT_TRUE(document.load_string(R"(<Vocations><vocation id="1" /></Vocations>)"));

	EXPECT_TRUE(readVocations(document).empty());
}

TEST_F(VocationReaderTest, LeavesOutAVocationWithoutId) {
	const auto vocations = read(R"(<vocation name="Nobody" /><vocation id="2" />)");

	EXPECT_EQ(vocations.size(), 1U);
	EXPECT_TRUE(vocations.contains(2));
	EXPECT_TRUE(hasLog("warning", "[Vocations] Missing vocation id"));
}

TEST_F(VocationReaderTest, ARepeatedIdChangesOnlyWhatItSays) {
	const auto vocations = read(R"(
		<vocation id="1" name="First" gainhp="10"><skill id="0" multiplier="1.2" /><formula armor="2" /></vocation>
		<vocation id="1" name="Second"><skill id="1" multiplier="1.3" /></vocation>
	)");

	ASSERT_EQ(vocations.size(), 1U);
	const auto &vocation = vocations.at(1);
	EXPECT_EQ(vocation.name, "Second");
	EXPECT_EQ(vocation.healthGain, 10U);
	EXPECT_EQ(vocation.skillMultipliers[0], 1.2f);
	EXPECT_EQ(vocation.skillMultipliers[1], 1.3f);
	EXPECT_EQ(vocation.factors.armor, 2.0f);
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationReaderTest, AWrongNumberIsZero) {
	// Text after the number has no log.
	EXPECT_EQ(readOne(R"(gainhp="5abc")").healthGain, 0U);
	EXPECT_EQ(readOne(R"(gainhp="1.5")").healthGain, 0U);
	EXPECT_EQ(countLogs(), 0U);

	for (const auto &text : { "", "abc", " 5", "-5", "4294967296" }) {
		const auto logsBefore = countLogs();
		EXPECT_EQ(readOne(fmt::format(R"(gainhp="{}")", text)).healthGain, 0U) << text;
		EXPECT_EQ(countLogs(), logsBefore + 1) << text;
	}
}

TEST_F(VocationReaderTest, ADecimalNumberIgnoresTheTextAfterIt) {
	EXPECT_EQ(readOne(R"(manamultiplier="1.5abc")").manaMultiplier, 1.5f);
	EXPECT_EQ(readOne(R"(manamultiplier="1,5")").manaMultiplier, 1.0f);
	EXPECT_EQ(readOne(R"(manamultiplier=" +1.5")").manaMultiplier, 1.5f);
	EXPECT_EQ(countLogs(), 0U);

	EXPECT_EQ(readOne(R"(manamultiplier="abc")").manaMultiplier, 0.0f);
	EXPECT_EQ(countLogs(), 1U);
}

TEST_F(VocationReaderTest, OnlyTheFirstLetterOfABooleanCounts) {
	for (const auto &text : { "1", "true", "Yes" }) {
		EXPECT_TRUE(readOne(fmt::format(R"(canCombat="{}")", text)).canCombat) << text;
	}
	for (const auto &text : { "", "0", "no", "on" }) {
		EXPECT_FALSE(readOne(fmt::format(R"(canCombat="{}")", text)).canCombat) << text;
	}
}

TEST_F(VocationReaderTest, TheSmallNumbersWrap) {
	const auto vocation = readOne(R"(clientid="256" baseid="257" soulmax="300")");

	EXPECT_EQ(vocation.clientId, 0U);
	EXPECT_EQ(vocation.baseId, 1U);
	EXPECT_EQ(vocation.soulMax, 44U);
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationReaderTest, AnIdThatIsNotANumberIsZero) {
	const auto vocations = read(R"(<vocation id="0" name="None" /><vocation id="wrong" name="Wrong" />)");

	ASSERT_EQ(vocations.size(), 1U);
	EXPECT_EQ(vocations.at(0).name, "Wrong");
}

TEST_F(VocationReaderTest, LeavesOutASkillThatDoesNotExist) {
	const auto vocation = readOne("", R"(<skill multiplier="9" /><skill id="13" multiplier="9" />)");

	EXPECT_EQ(vocation.skillMultipliers, VocationData {}.skillMultipliers);
	EXPECT_TRUE(hasLog("warning", "[Vocations] Missing skill id for vocation: 1"));
	EXPECT_TRUE(hasLog("warning", "[Vocations] No valid skill id: 13 for vocation: 1"));
}

TEST_F(VocationReaderTest, ASkillWithoutMultiplierDoesNotKeepTheDefault) {
	EXPECT_EQ(readOne("", R"(<skill id="1" />)").skillMultipliers[1], 0.0f);
	EXPECT_EQ(countLogs(), 1U);
}
