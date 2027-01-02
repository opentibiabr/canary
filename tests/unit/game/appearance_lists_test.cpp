/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "creatures/appearance/attached_effects/attached_effects.hpp"
#include "creatures/appearance/mounts/mounts.hpp"
#include "creatures/appearance/outfit/outfit.hpp"
#include "creatures/players/grouping/familiars.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <limits>
	#include <string>
	#include <pugixml.hpp>
#endif

#include "injection_fixture.hpp"

class AppearanceListsTest : public ::testing::Test {
protected:
	void SetUp() override {
		// The client files are not loaded, so the check of the look types would refuse all of them.
		m_previousConfig = g_configManager().getConfigFileLua();
		(void)g_configManager().setConfigFileLua(std::string { TESTS_SOURCE_DIR } + "/tests/fixture/config/appearance_lists_test.lua");
		ASSERT_TRUE(g_configManager().reload());
		ASSERT_FALSE(g_configManager().getBoolean(WARN_UNSAFE_SCRIPTS));
	}

	void TearDown() override {
		(void)g_configManager().setConfigFileLua(m_previousConfig);
	}

	template <typename List>
	void load(List &list, const char* text) {
		pugi::xml_document document;
		ASSERT_TRUE(document.load_string(text));
		list.load(document.first_child());
	}

private:
	InjectionFixture m_injection;
	std::string m_previousConfig;
};

TEST_F(AppearanceListsTest, LoadsOnlyTheValidOutfits) {
	Outfits outfits;
	load(outfits, R"(<outfits>
		<outfit type="0" looktype="136" name="Citizen" premium="no" unlocked="yes" enabled="yes" />
		<outfit type="1" looktype="128" name="Citizen" premium="yes" unlocked="no" from="store" />
		<outfit type="1" looktype="129" name="Off" enabled="no" />
		<outfit type="2" looktype="130" name="Wrong type" />
		<outfit looktype="131" name="Without type" />
		<outfit type="1" name="Without look type" />
	</outfits>)");

	ASSERT_EQ(1U, outfits.getOutfits(PLAYERSEX_FEMALE).size());
	ASSERT_EQ(1U, outfits.getOutfits(PLAYERSEX_MALE).size());

	const auto male = outfits.getOutfitByName(PLAYERSEX_MALE, "Citizen");
	ASSERT_NE(nullptr, male);
	EXPECT_EQ(128, male->lookType);
	EXPECT_TRUE(male->premium);
	EXPECT_FALSE(male->unlocked);
	EXPECT_EQ("store", male->from);
	EXPECT_EQ(136, outfits.getOutfitByName(PLAYERSEX_FEMALE, "Citizen")->lookType);

	EXPECT_EQ(nullptr, outfits.getOutfitByName(PLAYERSEX_MALE, "citizen"));
	EXPECT_EQ(nullptr, outfits.getOutfitByName(PLAYERSEX_MALE, "Off"));
}

TEST_F(AppearanceListsTest, KeepsTheMountsInTheOrderOfTheFile) {
	Mounts mounts;
	load(mounts, R"(<mounts>
		<mount id="2" clientid="369" name="Racing Bird" speed="10" premium="yes" type="quest" />
		<mount id="1" clientid="368" name="Widow Queen" speed="20" premium="no" />
	</mounts>)");

	ASSERT_EQ(2U, mounts.getMounts().size());
	EXPECT_EQ(2, mounts.getMounts()[0]->id);
	EXPECT_EQ(1, mounts.getMounts()[1]->id);

	const auto widow = mounts.getMountByID(1);
	ASSERT_NE(nullptr, widow);
	EXPECT_EQ(20, widow->speed);
	EXPECT_FALSE(widow->premium);
	EXPECT_EQ(widow, mounts.getMountByClientID(368));
	EXPECT_EQ(widow, mounts.getMountByName("widow QUEEN"));

	EXPECT_EQ(nullptr, mounts.getMountByID(3));
	EXPECT_EQ(nullptr, mounts.getMountByClientID(1));
	EXPECT_EQ(nullptr, mounts.getMountByName("Widow"));
}

TEST_F(AppearanceListsTest, DoesNotLoadAFamiliarThatIsOff) {
	Familiars familiars;
	load(familiars, R"(<familiars>
		<familiar vocation="1" lookType="994" name="Thundergiant" premium="yes" unlocked="no" enabled="yes" />
		<familiar vocation="1" lookType="995" name="Off" enabled="no" />
		<familiar vocation="1" lookType="996" name="Without the attribute" type="quest" />
		<familiar vocation="999" lookType="997" name="Wrong vocation" />
	</familiars>)");

	ASSERT_EQ(2U, familiars.getFamiliars(1).size());
	EXPECT_EQ("Thundergiant", familiars.getFamiliarByLookType(1, 994)->name);
	EXPECT_EQ(nullptr, familiars.getFamiliarByLookType(1, 995));
	EXPECT_EQ("quest", familiars.getFamiliarByLookType(1, 996)->type);
	EXPECT_EQ(nullptr, familiars.getFamiliarByLookType(2, 994));
}

TEST_F(AppearanceListsTest, HasNoFamiliarsForAnUnknownVocation) {
	const Familiars familiars;
	constexpr auto unknownVocation = std::numeric_limits<uint16_t>::max();

	EXPECT_TRUE(familiars.getFamiliars(unknownVocation).empty());
	EXPECT_EQ(nullptr, familiars.getFamiliarByLookType(unknownVocation, 994));
}

TEST_F(AppearanceListsTest, KeepsEachKindOfAttachedEffectApart) {
	AttachedEffects effects;
	load(effects, R"(<attachedeffects>
		<wing id="2" name="2 wings" />
		<aura id="8" name="8 aura" />
		<shader id="2" name="Outfit - Ghost" />
		<effect id="7" name="7 effect" />
	</attachedeffects>)");

	EXPECT_EQ("2 wings", effects.getWingByID(2)->name);
	EXPECT_EQ("Outfit - Ghost", effects.getShaderByID(2)->name);
	EXPECT_EQ("8 aura", effects.getAuraByID(8)->name);
	EXPECT_EQ("7 effect", effects.getEffectByID(7)->name);
	EXPECT_EQ(nullptr, effects.getAuraByID(2));
	EXPECT_EQ(nullptr, effects.getEffectByID(2));

	EXPECT_EQ(2, effects.getWingByName("2 WINGS")->id);
	EXPECT_EQ(2, effects.getShaderByName("outfit - ghost")->id);
	EXPECT_EQ(8, effects.getAuraByName("8 Aura")->id);
	EXPECT_EQ(7, effects.getEffectByName("7 Effect")->id);
	EXPECT_EQ(nullptr, effects.getWingByName("8 aura"));
}
