#include "config/configmanager.hpp"
#include "creatures/combat/spells.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/player.hpp"
#include "wizard/discovery/wizard_discovery_registry.hpp"
#include "wizard/discovery/wizard_discovery_system.hpp"
#include "wizard/mana/wizard_mana_system.hpp"
#include "wizard/potions/wizard_brewing_system.hpp"
#include "wizard/potions/wizard_potion_registry.hpp"
#include "wizard/potions/wizard_recipe_knowledge_system.hpp"
#include "wizard/potions/wizard_recipe_learning_system.hpp"
#include "wizard/progression/wizard_knowledge_system.hpp"
#include "wizard/progression/wizard_learning_system.hpp"
#include "wizard/progression/wizard_mastery_system.hpp"
#include "wizard/progression/wizard_progression_config.hpp"
#include "wizard/progression/wizard_skill_progression_system.hpp"
#include "wizard/spells/wizard_spell_registry.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

namespace {
	class WizardSkillProgressionTest : public ::testing::Test {
	protected:
		void SetUp() override {
			std::string error;
			ASSERT_TRUE(g_wizardProgression().load(std::string(TESTS_SOURCE_DIR) + "/data/wizard/progression.json", error)) << error;
			ASSERT_TRUE(g_wizardSpells().load(std::string(TESTS_SOURCE_DIR) + "/data/wizard/spells.json", error)) << error;
			ASSERT_TRUE(g_wizardPotions().load(std::string(TESTS_SOURCE_DIR) + "/data/wizard/potions.json", error)) << error;
		}
	};
}

TEST_F(WizardSkillProgressionTest, GlobalSkillCurveThresholdsAndSaturationAreDeterministic) {
	EXPECT_EQ(WizardSkillProgressionSystem::calculateThreshold(1), 0u);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateThreshold(2), 100u);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateThreshold(20), 1900u);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateThreshold(50), 9400u);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateThreshold(80), 27400u);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateThreshold(95), 49900u);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateThreshold(100), 64900u);

	EXPECT_EQ(WizardSkillProgressionSystem::calculateLevel(0), 1);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateLevel(99), 1);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateLevel(100), 2);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateLevel(1900), 20);
	EXPECT_EQ(WizardSkillProgressionSystem::calculateLevel(999999), 100);
}

TEST_F(WizardSkillProgressionTest, AffinityParserAndArchetypeMultipliersDifferentiateBuilds) {
	WizardAffinity parsed = WizardAffinity::NONE;
	EXPECT_TRUE(parseWizardAffinity("archmage", parsed));
	EXPECT_EQ(parsed, WizardAffinity::ARCHMAGE);
	EXPECT_TRUE(parseWizardAffinity("OVERLORD", parsed));
	EXPECT_EQ(parsed, WizardAffinity::OVERLORD);
	EXPECT_TRUE(parseWizardAffinity("Alchemist", parsed));
	EXPECT_EQ(parsed, WizardAffinity::ALCHEMIST);
	EXPECT_TRUE(parseWizardAffinity("duelist", parsed));
	EXPECT_EQ(parsed, WizardAffinity::DUELIST);
	EXPECT_TRUE(parseWizardAffinity("none", parsed));
	EXPECT_EQ(parsed, WizardAffinity::NONE);
	EXPECT_FALSE(parseWizardAffinity("paladin", parsed));

	auto archmage = std::make_shared<Player>();
	WizardSkillProgressionSystem::setAffinity(archmage, WizardAffinity::ARCHMAGE);
	const auto knowGain = WizardSkillProgressionSystem::addSkillXp(archmage, WizardSkill::MAGICAL_KNOWLEDGE, 100);
	EXPECT_EQ(knowGain.xpGranted, 120u);
	EXPECT_EQ(archmage->getWizardSkills().getMagicalKnowledge(), 2);

	auto overlord = std::make_shared<Player>();
	WizardSkillProgressionSystem::setAffinity(overlord, WizardAffinity::OVERLORD);
	const auto powerGain = WizardSkillProgressionSystem::addSkillXp(overlord, WizardSkill::MAGICAL_POWER, 100);
	EXPECT_EQ(powerGain.xpGranted, 125u);
	EXPECT_EQ(overlord->getWizardSkills().getMagicalPower(), 2);

	auto duelist = std::make_shared<Player>();
	WizardSkillProgressionSystem::setAffinity(duelist, WizardAffinity::DUELIST);
	ASSERT_TRUE(duelist->learnWizardSpell(9001));
	WizardMasterySystem::grantMeaningfulUse(duelist, 9001, 1);
	EXPECT_EQ(duelist->getWizardSpellProgress(9001)->masteryXp, 11u);
}

TEST_F(WizardSkillProgressionTest, CombatExperienceRewardsPveAndBoostsPvpWhileIgnoringZeroTargets) {
	auto pvePlayer = std::make_shared<Player>();
	WizardSkillProgressionSystem::grantCombatExperience(pvePlayer, 0, 0);
	EXPECT_EQ(pvePlayer->getWizardSkills().getXp(WizardSkill::MAGICAL_POWER), 0u);
	EXPECT_EQ(pvePlayer->getWizardSkills().getXp(WizardSkill::SKILL_COMBAT), 0u);

	WizardSkillProgressionSystem::grantCombatExperience(pvePlayer, 1, 0);
	EXPECT_EQ(pvePlayer->getWizardSkills().getXp(WizardSkill::MAGICAL_POWER), 12u);
	EXPECT_EQ(pvePlayer->getWizardSkills().getXp(WizardSkill::MAGICAL_CONTROL), 8u);
	EXPECT_EQ(pvePlayer->getWizardSkills().getXp(WizardSkill::SKILL_COMBAT), 10u);

	auto pvpPlayer = std::make_shared<Player>();
	WizardSkillProgressionSystem::grantCombatExperience(pvpPlayer, 1, 1);
	EXPECT_EQ(pvpPlayer->getWizardSkills().getXp(WizardSkill::MAGICAL_POWER), 18u);
	EXPECT_EQ(pvpPlayer->getWizardSkills().getXp(WizardSkill::MAGICAL_CONTROL), 8u);
	EXPECT_EQ(pvpPlayer->getWizardSkills().getXp(WizardSkill::SKILL_COMBAT), 15u);
}

TEST_F(WizardSkillProgressionTest, BrewingGrantsControlXpAndAlchemistImprovesQualityAndBrewXp) {
	auto neutral = std::make_shared<Player>();
	auto alchemist = std::make_shared<Player>();
	WizardSkillProgressionSystem::setAffinity(alchemist, WizardAffinity::ALCHEMIST);

	for (const auto &player : { neutral, alchemist }) {
		player->setWizardSkill(WizardSkill::MAGICAL_KNOWLEDGE, 20);
		ASSERT_EQ(WizardRecipeKnowledgeSystem::addKnowledge(player, 7001, 100, WizardKnowledgeSource::READING), WizardRecipeKnowledgeResult::SUCCESS);
		ASSERT_EQ(WizardRecipeLearningSystem::learn(player, 7001), WizardRecipeLearningResult::SUCCESS);
	}

	const std::vector<WizardIngredientInput> ingredients { { 266, 1, 50 }, { 268, 2, 50 } };
	const auto neutralBrew = WizardBrewingSystem::brew(neutral, 7001, ingredients);
	const auto alchemistBrew = WizardBrewingSystem::brew(alchemist, 7001, ingredients);
	ASSERT_EQ(neutralBrew.code, WizardBrewResultCode::SUCCESS);
	ASSERT_EQ(alchemistBrew.code, WizardBrewResultCode::SUCCESS);

	EXPECT_EQ(alchemistBrew.quality, neutralBrew.quality + 5);
	EXPECT_GT(alchemistBrew.xpGranted, neutralBrew.xpGranted);
	EXPECT_EQ(neutral->getWizardSkills().getXp(WizardSkill::MAGICAL_CONTROL), 12u);
	EXPECT_EQ(alchemist->getWizardSkills().getXp(WizardSkill::MAGICAL_CONTROL), 14u);
}

TEST_F(WizardSkillProgressionTest, DiscoveryAndLearningOrganicallyAdvanceMagicalKnowledge) {
	std::ifstream input(std::string(TESTS_SOURCE_DIR) + "/data/wizard/discoveries.json");
	auto json = nlohmann::json::parse(input);
	for (auto &location : json["locations"]) {
		if (location.contains("position")) {
			location["position"] = { { "x", 1 }, { "y", 1 }, { "z", 0 } };
		} else {
			location["area"] = { { "from", { { "x", 1 }, { "y", 1 }, { "z", 0 } } }, { "to", { { "x", 1 }, { "y", 1 }, { "z", 0 } } } };
		}
	}
	json["discoveries"][1]["rewards"].push_back({ { "type", "MAGICAL_KNOWLEDGE_XP" }, { "amount", 70 } });
	const auto path = std::filesystem::temp_directory_path() / "wizard_discovery_knowledge_xp.json";
	std::ofstream output(path);
	output << json.dump();
	output.close();
	std::string error;
	ASSERT_TRUE(g_wizardDiscoveries().load(path.string(), error)) << error;

	auto player = std::make_shared<Player>();
	ASSERT_EQ(WizardDiscoverySystem::interact(player, 62001, { 1, 1, 0 }), WizardDiscoveryResult::SUCCESS);
	// 70 explicit reward XP + 40 reading discovery XP = 110 XP -> Level 2
	EXPECT_EQ(player->getWizardSkills().getXp(WizardSkill::MAGICAL_KNOWLEDGE), 110u);
	EXPECT_EQ(player->getWizardSkills().getMagicalKnowledge(), 2);

	player->setWizardSkill(WizardSkill::MAGICAL_KNOWLEDGE, 20);
	const auto beforeLearnXp = player->getWizardSkills().getXp(WizardSkill::MAGICAL_KNOWLEDGE);
	ASSERT_EQ(WizardKnowledgeSystem::setKnowledge(player, 9001, 100, WizardKnowledgeSource::READING), WizardKnowledgeResult::SUCCESS);
	ASSERT_EQ(WizardLearningSystem::learn(player, 9001), WizardLearningResult::SUCCESS);
	EXPECT_EQ(player->getWizardSkills().getXp(WizardSkill::MAGICAL_KNOWLEDGE), beforeLearnXp + 60u);
}

TEST_F(WizardSkillProgressionTest, WizardModeSyncsPlayerMaxManaAndBlocksTraditionalSpells) {
	class TestTraditionalSpell final : public Spell {
	public:
		bool castSpell(const std::shared_ptr<Creature> &) override {
			return false;
		}
		bool castSpell(const std::shared_ptr<Creature> &, const std::shared_ptr<Creature> &) override {
			return false;
		}
		[[nodiscard]] bool isInstant() const override {
			return true;
		}
		bool check(const std::shared_ptr<Player> &player) const {
			return playerSpellCheck(player);
		}
	};

	const bool previousMode = g_configManager().getBoolean(WIZARD_MODE_ONLY);
	g_configManager().setBooleanForTesting(WIZARD_MODE_ONLY, true);

	auto player = std::make_shared<Player>();
	auto normalGroup = std::make_shared<Group>();
	player->setGroup(normalGroup);
	player->setWizardSkill(WizardSkill::MAGICAL_POWER, 50);
	player->setWizardSkill(WizardSkill::MAGICAL_CONTROL, 25);

	const uint32_t expectedMana = WizardManaSystem::calculateMaxMana(player->getWizardSkills(), g_wizardProgression().get().mana);
	EXPECT_EQ(player->getWizardMaxMana(), expectedMana);
	EXPECT_EQ(player->getMaxMana(), expectedMana);

	TestTraditionalSpell classicSpell;
	EXPECT_FALSE(classicSpell.check(player));

	auto godGroup = std::make_shared<Group>();
	godGroup->flags[static_cast<size_t>(PlayerFlags_t::IgnoreSpellCheck)] = true;
	player->setGroup(godGroup);
	EXPECT_TRUE(classicSpell.check(player));

	g_configManager().setBooleanForTesting(WIZARD_MODE_ONLY, previousMode);
}
