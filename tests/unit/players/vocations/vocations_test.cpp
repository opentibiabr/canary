/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "vocations_test_fixture.hpp"

#include "creatures/players/vocations/vocation.hpp"
#include "enums/player_wheel.hpp"
#include "items/item.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <vector>

	#include <magic_enum/magic_enum.hpp>
#endif

class VocationRegistryTest : public VocationsTest {
protected:
	void load(const std::string &elements) {
		m_vocations.replaceAll(read(elements));
	}

	[[nodiscard]] const Vocations &getRegistry() const {
		return m_vocations;
	}

	[[nodiscard]] const std::vector<WheelGemSupremeModifier_t> &getModifiers(uint16_t id) const {
		return m_vocations.getVocations().at(id)->getSupremeGemModifiers();
	}

private:
	Vocations m_vocations;
};

TEST_F(VocationRegistryTest, FindsAVocationById) {
	load(R"(<vocation id="4" name="Knight" />)");

	const auto vocation = getRegistry().getVocation(4);
	ASSERT_NE(vocation, nullptr);
	EXPECT_EQ(vocation->getId(), 4U);
	EXPECT_EQ(vocation->getVocName(), "Knight");

	EXPECT_EQ(getRegistry().getVocation(5), nullptr);
	EXPECT_TRUE(hasLog("warning", "[Vocations] Vocation 5 not found"));
}

TEST_F(VocationRegistryTest, ALoadReplacesTheVocations) {
	load(R"(<vocation id="0" /><vocation id="1" name="Old" /><vocation id="2" />)");
	const auto old = getRegistry().getVocation(1);

	load(R"(<vocation id="0" /><vocation id="1" name="New" />)");

	EXPECT_EQ(old->getVocName(), "Old");
	EXPECT_EQ(getRegistry().getVocation(1)->getVocName(), "New");
	EXPECT_EQ(getRegistry().getVocations().size(), 2U);
}

TEST_F(VocationRegistryTest, FindsTheFirstVocationWithAName) {
	load(R"(
		<vocation id="0" name="None" />
		<vocation id="7" name="Royal Paladin" />
		<vocation id="3" name="Paladin" />
		<vocation id="9" name="PALADIN" />
	)");

	EXPECT_EQ(getRegistry().getVocationId("paladin"), 3U);
	EXPECT_EQ(getRegistry().getVocationId("ROYAL paladin"), 7U);
	for (const auto &name : { "none", "pala", "paladins", "3", "" }) {
		EXPECT_EQ(getRegistry().getVocationId(name), VOCATION_NONE) << name;
	}
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationRegistryTest, FindsTheFirstPromotion) {
	load(R"(
		<vocation id="0" fromvoc="0" />
		<vocation id="1" fromvoc="1" />
		<vocation id="2" fromvoc="2" />
		<vocation id="8" fromvoc="1" />
		<vocation id="5" fromvoc="1" />
	)");

	EXPECT_EQ(getRegistry().getPromotedVocation(1), 5U);
	EXPECT_EQ(getRegistry().getPromotedVocation(2), VOCATION_NONE);
	EXPECT_EQ(getRegistry().getPromotedVocation(0), VOCATION_NONE);
	EXPECT_EQ(getRegistry().getPromotedVocation(99), VOCATION_NONE);
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationRegistryTest, WithoutFromvocItIsAPromotionOfTheVocationZero) {
	load(R"(<vocation id="0" /><vocation id="3" />)");

	EXPECT_EQ(getRegistry().getPromotedVocation(0), 3U);
}

TEST_F(VocationRegistryTest, TheSupremeModifiersAreTheOnesOfTheBase) {
	// The base comes after, and only its name counts.
	load(R"(<vocation id="1" name="Knight" baseid="2" /><vocation id="2" name="DRUID" baseid="2" />)");

	std::vector<WheelGemSupremeModifier_t> expected;
	for (const auto &[modifier, name] : magic_enum::enum_entries<WheelGemSupremeModifier_t>()) {
		if (name.starts_with("General_") || name.starts_with("SorcererDruid_") || name.starts_with("Druid_")) {
			expected.push_back(modifier);
		}
	}
	EXPECT_EQ(expected.size(), 23U);
	EXPECT_EQ(getModifiers(1), expected);
	EXPECT_EQ(getModifiers(2), expected);
	EXPECT_EQ(countLogs(), 0U);
}

TEST_F(VocationRegistryTest, WithoutAKnownBaseThereAreOnlyGeneralModifiers) {
	load(R"(<vocation id="0" name="None" /><vocation id="1" name="Knight" /><vocation id="2" name="Druid" baseid="11" />)");

	const std::vector general {
		WheelGemSupremeModifier_t::General_Dodge,
		WheelGemSupremeModifier_t::General_CriticalDamage,
		WheelGemSupremeModifier_t::General_LifeLeech,
		WheelGemSupremeModifier_t::General_ManaLeech,
		WheelGemSupremeModifier_t::General_RevelationMastery_GiftOfLife,
	};
	EXPECT_EQ(getModifiers(0), general);
	EXPECT_EQ(getModifiers(1), general);
	EXPECT_EQ(getModifiers(2), general);

	EXPECT_EQ(countLogs(), 1U);
	EXPECT_TRUE(hasLog("warning", "[Vocations] Vocation 2 has a base vocation that does not exist: 11"));
}

TEST_F(VocationRegistryTest, AGemIsFoundByTheNameOfItsItem) {
	const auto item = Item::items.nameToItems.emplace("vocation test gem", uint16_t { 1234 });
	load(R"(<vocation id="0"><gem quality="1" name="Vocation Test Gem" /><gem quality="2" name="vocation gem that does not exist" /></vocation>)");

	const auto vocation = getRegistry().getVocation(0);
	EXPECT_EQ(vocation->getWheelGemId(WheelGemQuality_t::Lesser), 0U);
	EXPECT_EQ(vocation->getWheelGemId(WheelGemQuality_t::Regular), 1234U);
	EXPECT_EQ(vocation->getWheelGemId(WheelGemQuality_t::Greater), 0U);
	EXPECT_EQ(vocation->getWheelGemId(static_cast<WheelGemQuality_t>(3)), 0U);
	Item::items.nameToItems.erase(item);
}

TEST_F(VocationRegistryTest, TheFileOfTheServerIsRight) {
	pugi::xml_document document;
	ASSERT_TRUE(document.load_file((std::string(TESTS_SOURCE_DIR) + "/data/XML/vocations.xml").c_str()));
	Vocations vocations;
	vocations.replaceAll(readVocations(document));

	EXPECT_EQ(countLogs(), 0U);
	EXPECT_EQ(vocations.getVocations().size(), 11U);
	for (const auto &[id, vocation] : vocations.getVocations()) {
		EXPECT_EQ(vocation->getSupremeGemModifiers().size(), id == VOCATION_NONE ? 5U : 23U) << id;
		EXPECT_GT(vocation->getReqMana(2), vocation->getReqMana(1)) << id;
	}
}
