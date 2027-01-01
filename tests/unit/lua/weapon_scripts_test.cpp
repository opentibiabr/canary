/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "config/configmanager.hpp"
#include "creatures/combat/combat.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "items/containers/container.hpp"
#include "items/functions/item/item_parse.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "items/weapons/weapons.hpp"
#include "lua/creature/creatureevent.hpp"
#include "lua/creature/movement.hpp"
#include "lua/functions/events/move_event_functions.hpp"
#include "lua/functions/items/weapon_functions.hpp"
#include "lua/global/lua_variant.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <fstream>
	#include <functional>
	#include <random>
	#include <set>
#endif

/// Attacks with real weapons of scripts and of items.xml. The player has no client, so the tests see what an attack does and what it
/// costs, but not its effects.
class WeaponScriptsTest : public ScriptEventsTest {
protected:
	static constexpr uint16_t groundId = 1;
	static constexpr uint16_t swordId = 2;
	static constexpr uint16_t starId = 3;
	static constexpr uint16_t bowId = 4;
	static constexpr uint16_t arrowId = 5;
	static constexpr uint16_t quiverId = 6;
	static constexpr uint16_t wandId = 7;
	static constexpr uint16_t ringId = 8;
	static constexpr uint16_t helmetId = 9;
	static constexpr uint16_t lastId = helmetId;

	void SetUp() override {
		ScriptEventsTest::SetUp();
		UPDATE_OTSYS_TIME();
		m_previousConfig = g_configManager().getConfigFileLua();
		m_config = std::filesystem::current_path() / fmt::format("canary_weapon_test_{:08x}.lua", std::random_device {}());
		configure("");
		WeaponFunctions::init(g_luaEnvironment().getLuaState());

		std::vector<ItemType> types(lastId + 1);
		for (uint16_t id = 0; id <= lastId; ++id) {
			types[id].id = id;
			types[id].movable = true;
		}
		types[groundId].group = ITEM_GROUP_GROUND;
		types[swordId].name = "sword";
		types[starId].name = "star";
		types[starId].stackable = true;
		types[starId].shootRange = 7;
		types[bowId].name = "bow";
		types[bowId].ammoType = AMMO_ARROW;
		types[bowId].shootRange = 7;
		types[bowId].weaponType = WEAPON_DISTANCE;
		types[arrowId].name = "arrow";
		types[arrowId].ammoType = AMMO_ARROW;
		types[arrowId].stackable = true;
		types[quiverId].type = ITEM_TYPE_QUIVER;
		types[quiverId].group = ITEM_GROUP_CONTAINER;
		types[quiverId].maxItems = 4;
		types[wandId].name = "wand of vortex";
		types[wandId].shootRange = 4;
		m_otherTypes = std::exchange(Item::items.getItems(), std::move(types));
		ASSERT_TRUE(Item::items[quiverId].isQuiver());

		g_weapons().clear();
		g_vocations().replaceAll({ { 1, VocationData {} } });
		++s_row;
		m_player = createPlayer("Hero");
		m_player->setGroup(std::make_shared<Group>());
		ASSERT_TRUE(m_player->setVocation(1));
		place(m_player, 0, 0);
		m_player->setVarStats(STAT_MAXMANAPOINTS, 500);
		m_player->changeMana(500);
		m_player->changeSoul(50);
		m_player->onAttackedCreatureBlockHit(BLOCK_NONE);
		m_target = addMonster(1, 0);
	}

	void TearDown() override {
		setAction(nullptr);
		g_weapons().clear();
		for (const auto &creature : m_creatures) {
			if (const auto tile = creature->getTile(); tile && !creature->isRemoved()) {
				tile->removeCreature(creature);
			}
		}
		m_creatures.clear();
		m_target.reset();
		m_player.reset();
		Item::items.getItems() = std::move(m_otherTypes);
		configure("");
		(void)g_configManager().setConfigFileLua(m_previousConfig);
		std::filesystem::remove(m_config);
		ScriptEventsTest::TearDown();
	}

	/// The values of the server for the test. The others keep their defaults.
	void configure(const std::string &values) const {
		std::ofstream(m_config) << values << '\n';
		(void)g_configManager().setConfigFileLua(m_config.string());
		ASSERT_TRUE(g_configManager().reload());
	}

	/// Each test has its own row of the map. The player is in 0, 0.
	static Position at(int32_t x, int32_t y) {
		return Position(static_cast<uint16_t>(4000 + x), static_cast<uint16_t>(4000 + s_row * 20 + y), 7);
	}
	static std::shared_ptr<Tile> tileAt(int32_t x, int32_t y) {
		const auto tile = g_game().map.getOrCreateTile(at(x, y), true);
		if (!tile->getGround()) {
			tile->setGround(std::make_shared<Item>(groundId));
		}
		return tile;
	}
	void place(const std::shared_ptr<Creature> &creature, int32_t x, int32_t y) {
		tileAt(x, y)->internalAddThing(creature);
		m_creatures.push_back(creature);
	}
	std::shared_ptr<Monster> addMonster(int32_t x, int32_t y, const std::string &name = "Rat") {
		const auto monster = createMonster(name);
		monster->setID();
		place(monster, x, y);
		return monster;
	}

	/// The script leaves the weapon in the global "weapon".
	void registerWeapon(const std::string &type, uint16_t id, const std::string &settings) const {
		EXPECT_EQ("true", run(fmt::format("weapon = Weapon({}) weapon:id({}) {} return tostring(weapon:register())", type, id, settings)));
	}
	/// A thrown weapon that always hits, or never.
	void registerStar(bool hits, const std::string &settings) const {
		registerWeapon(std::to_string(WEAPON_MISSILE), starId, fmt::format("weapon:hitChance({}) {}", hits ? 100 : -1, settings));
	}
	static std::string onUse(const std::string &body) {
		return "weapon:onUseWeapon(function(...) " + body + " end) ";
	}

	std::shared_ptr<Item> wear(uint16_t id, Slots_t slot = CONST_SLOT_LEFT, uint16_t count = 0) const {
		const auto item = id == quiverId ? std::make_shared<Container>(id) : std::make_shared<Item>(id, count);
		std::static_pointer_cast<Cylinder>(m_player)->internalAddThing(slot, item);
		return item;
	}
	std::shared_ptr<Item> wearWithCharges(uint16_t id, Slots_t slot, uint16_t charges) const {
		// Without charges in its type, the server does not change the ones of the item.
		Item::items.getItemType(id).charges = 10;
		const auto item = wear(id, slot);
		item->setAttribute(ItemAttribute_t::CHARGES, charges);
		return item;
	}
	/// A bow, and arrows in the quiver.
	std::shared_ptr<Item> wearBow(uint16_t arrows) const {
		wear(bowId);
		const auto quiver = wear(quiverId, CONST_SLOT_RIGHT);
		const auto ammunition = std::make_shared<Item>(arrowId, arrows);
		quiver->getContainer()->addItem(ammunition);
		return ammunition;
	}

	bool attack(const std::shared_ptr<Item> &item, const std::shared_ptr<Creature> &target) const {
		const auto weapon = g_weapons().getWeapon(item);
		if (!weapon) {
			ADD_FAILURE() << "the item has no weapon";
			return false;
		}
		return weapon->useWeapon(m_player, item, target);
	}
	bool attack(const std::shared_ptr<Item> &item) const {
		return attack(item, m_target);
	}

	/// Writes the damage that arrives in this monster, and nothing is hurt.
	void watchDamage(const std::shared_ptr<Creature> &creature, const std::string &body = "") const {
		run("local event = CreatureEvent('Watch') event:type('healthchange') event:onHealthChange(function(creature, attacker, first, firstType, second) "
		    "write(first, second) "
		    + body + " return 0, firstType, 0, 0 end) event:register()");
		EXPECT_TRUE(creature->registerCreatureEvent("Watch"));
	}

	[[nodiscard]] const std::shared_ptr<Player> &player() const {
		return m_player;
	}
	[[nodiscard]] const std::shared_ptr<Monster> &target() const {
		return m_target;
	}

private:
	inline static uint16_t s_row = 0;
	std::shared_ptr<Player> m_player;
	std::shared_ptr<Monster> m_target;
	std::vector<std::shared_ptr<Creature>> m_creatures;
	std::vector<ItemType> m_otherTypes;
	std::filesystem::path m_config;
	std::string m_previousConfig;
};

using Texts = std::vector<std::string>;

// The script

TEST_F(WeaponScriptsTest, AHitReceivesTheTarget) {
	registerStar(true, onUse("local player, variant = ... write(select('#', ...), player, variant.type, variant.number, variant.pos)"));
	EXPECT_TRUE(attack(wear(starId)));
	EXPECT_EQ((Texts { fmt::format("2 Player:Hero {} {} nil", static_cast<int>(VARIANT_NUMBER), target()->getID()) }), takeTexts());
}

TEST_F(WeaponScriptsTest, AMissReceivesTheLandingPlace) {
	registerStar(false, onUse("local player, variant = ... write(select('#', ...), player, variant.type, variant.number, variant.pos.x, variant.pos.y, variant.pos.z)"));
	EXPECT_TRUE(attack(wear(starId)));
	const auto place = at(1, 0);
	EXPECT_EQ((Texts { fmt::format("2 Player:Hero {} nil {} {} {}", static_cast<int>(VARIANT_TARGETPOSITION), place.x, place.y, place.z) }), takeTexts());
}

TEST_F(WeaponScriptsTest, TheAnswerOfTheScriptChangesNothing) {
	const auto star = wear(starId, CONST_SLOT_LEFT, 10);
	uint16_t left = 10;
	for (const std::string answer : { "return true", "return false", "return nil", "", "error('broken')" }) {
		registerStar(true, onUse("write('call') " + answer) + "weapon:action('removecount') weapon:mana(10)");
		const auto mana = player()->getMana();
		EXPECT_TRUE(attack(star)) << answer;
		EXPECT_EQ(--left, star->getItemCount()) << answer;
		EXPECT_EQ(mana - 10, player()->getMana()) << answer;
		EXPECT_EQ(1U, takeTexts().size()) << answer;
	}
	EXPECT_EQ(1U, countLogs("error", "broken"));
}

TEST_F(WeaponScriptsTest, AWeaponWithoutItsFunctionDoesNoDamage) {
	const auto star = wear(starId, CONST_SLOT_LEFT, 10);
	watchDamage(target());
	for (const std::string before : { "", "weapon:onUseWeapon(function() write('call') end) " }) {
		registerStar(true, before + "write(weapon:onUseWeapon(5)) weapon:action('removecount')");
		EXPECT_EQ((Texts { "false" }), takeTexts());
		const auto count = star->getItemCount();
		EXPECT_TRUE(attack(star));
		EXPECT_EQ(count - 1, star->getItemCount()) << "the attack still costs an item";
		EXPECT_TRUE(takeTexts().empty());
	}
	EXPECT_EQ(2U, countLogs("error", "[Weapon::bindFunction] Failed to load event."));
}

TEST_F(WeaponScriptsTest, TheCallsHaveALimit) {
	registerStar(true, onUse("write('call') act()") + "weapon:action('removecount')");
	const auto star = wear(starId, CONST_SLOT_LEFT, 50);
	setAction([this, star] {
		attack(star);
	});
	EXPECT_TRUE(attack(star));
	const auto calls = takeTexts().size();
	EXPECT_EQ(16U, calls);
	EXPECT_EQ(50 - calls - 1, star->getItemCount()) << "the refused call also costs an item";
	EXPECT_EQ(1U, countLogs("error", fmt::format("[Weapon::executeUseWeapon - Player Hero weaponId {}]Call stack overflow", starId)));
}

TEST_F(WeaponScriptsTest, AScriptCanRemoveAllTheWeapons) {
	registerStar(true, onUse("act()") + "weapon:action('removecount')");
	const auto star = wear(starId, CONST_SLOT_LEFT, 5);
	setAction([] {
		g_weapons().clear();
	});
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(4, star->getItemCount()) << "the attack goes on to its end";
	EXPECT_EQ(nullptr, g_weapons().getWeapon(star));
}

TEST_F(WeaponScriptsTest, ACleaveDoesNotCallTheScript) {
	Item::items.getItemType(swordId).getAbilities().cleavePercent = 50;
	registerWeapon(std::to_string(WEAPON_SWORD), swordId, onUse("local _, variant = ... write(variant.number)") + "weapon:mana(10)");
	addMonster(1, 1);
	EXPECT_TRUE(attack(wear(swordId)));
	EXPECT_EQ((Texts { std::to_string(target()->getID()) }), takeTexts());
	EXPECT_EQ(490U, player()->getMana()) << "the cleave costs nothing";
}

// The costs

TEST_F(WeaponScriptsTest, AnAttackCostsManaHealthAndSoul) {
	registerStar(true, onUse("") + "weapon:mana(20) weapon:health(30) weapon:soul(4)");
	const auto health = player()->getHealth();
	EXPECT_TRUE(attack(wear(starId)));
	EXPECT_EQ(480U, player()->getMana());
	EXPECT_EQ(health - 30, player()->getHealth());
	EXPECT_EQ(46, player()->getSoul());
}

TEST_F(WeaponScriptsTest, APercentCountsOnlyWithoutAFixedCost) {
	registerStar(true, onUse("") + "weapon:manaPercent(10) weapon:healthPercent(10)");
	const auto star = wear(starId);
	const auto health = player()->getHealth();
	const auto maxMana = player()->getMaxMana();
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(500 - maxMana / 10, player()->getMana());
	EXPECT_EQ(health - player()->getMaxHealth() / 10, player()->getHealth());

	registerStar(true, onUse("") + "weapon:manaPercent(10) weapon:mana(1)");
	const auto mana = player()->getMana();
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(mana - 1, player()->getMana());
}

TEST_F(WeaponScriptsTest, AnAttackThatCannotBePaidDoesNotHappen) {
	const auto star = wear(starId, CONST_SLOT_LEFT, 5);
	for (const std::string cost : { "weapon:mana(501)", "weapon:health(100000)", "weapon:soul(51)", "weapon:level(500)", "weapon:magicLevel(50)" }) {
		registerStar(true, onUse("write('call')") + cost + " weapon:action('removecount')");
		EXPECT_FALSE(attack(star)) << cost;
	}
	EXPECT_TRUE(takeTexts().empty());
	EXPECT_EQ(5, star->getItemCount());
}

TEST_F(WeaponScriptsTest, AHugePercentCannotBePaid) {
	// As a signed number of 32 bits, 3,000,000,000 would be a negative cost, which gives health.
	constexpr uint64_t cost = 3'000'000'000;
	const auto star = wear(starId);
	const auto health = player()->getHealth();
	registerStar(true, onUse("write('call')") + fmt::format("weapon:healthPercent({})", cost * 100 / player()->getMaxHealth()));
	EXPECT_FALSE(attack(star));
	EXPECT_EQ(health, player()->getHealth());
	registerStar(true, onUse("write('call')") + fmt::format("weapon:manaPercent({})", cost * 100 / player()->getMaxMana()));
	EXPECT_FALSE(attack(star));
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(WeaponScriptsTest, TheSkillAdvancesBeforeTheCosts) {
	run("local event = CreatureEvent('Advance') event:type('advance') event:onAdvance(function(_, skill, old, new) write('skill', skill, new) act() return true end) event:register()");
	registerStar(true, onUse("write('script')") + "weapon:mana(20) weapon:action('removecount')");
	const auto star = wear(starId, CONST_SLOT_LEFT, 5);
	const auto needed = player()->getVocation()->getReqSkillTries(SKILL_DISTANCE, 11);
	player()->addSkillAdvance(SKILL_DISTANCE, needed - 1);
	ASSERT_TRUE(takeTexts().empty());

	uint32_t mana = 0;
	uint16_t count = 0;
	setAction([this, star, &mana, &count] {
		mana = player()->getMana();
		count = star->getItemCount();
	});
	EXPECT_TRUE(attack(star));
	EXPECT_EQ((Texts { "script", fmt::format("skill {} 11", static_cast<int>(SKILL_DISTANCE)) }), takeTexts());
	EXPECT_EQ(500U, mana);
	EXPECT_EQ(5, count);
	EXPECT_EQ(480U, player()->getMana());
	EXPECT_EQ(4, star->getItemCount());
}

TEST_F(WeaponScriptsTest, TheTriesDependOnTheLastHit) {
	registerStar(true, onUse(""));
	const auto star = wear(starId);
	const auto needed = static_cast<double>(player()->getVocation()->getReqSkillTries(SKILL_DISTANCE, 11));
	uint32_t tries = 0;
	for (const auto &[blockType, expected] : std::initializer_list<std::pair<BlockType_t, uint32_t>> { { BLOCK_NONE, 2 }, { BLOCK_ARMOR, 1 }, { BLOCK_DEFENSE, 1 }, { BLOCK_IMMUNITY, 0 } }) {
		player()->onAttackedCreatureBlockHit(blockType);
		EXPECT_TRUE(attack(star));
		tries += expected;
		EXPECT_NEAR(100.0 * tries / needed, player()->getSkillPercent(SKILL_DISTANCE), 0.011) << static_cast<int>(blockType);
	}
}

TEST_F(WeaponScriptsTest, AWeaponThatBreaksDoesNotMove) {
	const auto star = wear(starId, CONST_SLOT_LEFT, 5);
	registerStar(true, onUse("") + "weapon:breakChance(100) weapon:action('move')");
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(4, star->getItemCount());
	EXPECT_EQ(0U, tileAt(1, 0)->getItemCount());

	registerStar(true, onUse("") + "weapon:action('move')");
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(3, star->getItemCount());
	EXPECT_EQ(1U, tileAt(1, 0)->getItemCount());
}

TEST_F(WeaponScriptsTest, TheServerCanKeepTheFirstAmmunition) {
	const auto star = wear(starId, CONST_SLOT_LEFT, 5);
	registerStar(true, onUse("") + "weapon:breakChance(100)");
	configure("removeBeginningWeaponAmmunition = false");
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(4, star->getItemCount()) << "only some names are kept";

	Item::items.getItemType(starId).name = "spear";
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(4, star->getItemCount()) << "it does not break";
	registerStar(true, onUse("") + "weapon:action('removecount')");
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(4, star->getItemCount()) << "and it is not removed";

	configure("");
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(3, star->getItemCount());
	configure("removeWeaponAmmunition = false");
	EXPECT_TRUE(attack(star));
	EXPECT_EQ(3, star->getItemCount());
}

TEST_F(WeaponScriptsTest, AnAttackTakesACharge) {
	registerWeapon(std::to_string(WEAPON_SWORD), swordId, onUse("") + "weapon:action('removecharge')");
	const auto sword = wearWithCharges(swordId, CONST_SLOT_LEFT, 5);
	EXPECT_TRUE(attack(sword));
	EXPECT_EQ(4, sword->getCharges());
	configure("removeWeaponCharges = false");
	EXPECT_TRUE(attack(sword));
	EXPECT_EQ(4, sword->getCharges());
}

TEST_F(WeaponScriptsTest, TheFirstWandsCanGiveTheManaBack) {
	registerWeapon(std::to_string(WEAPON_WAND), wandId, onUse("") + "weapon:mana(20)");
	const auto wand = wear(wandId);
	EXPECT_TRUE(attack(wand));
	EXPECT_EQ(480U, player()->getMana());
	configure("refundBeginningWeaponMana = true");
	EXPECT_TRUE(attack(wand));
	EXPECT_EQ(480U, player()->getMana());
}

// The check and the shot

TEST_F(WeaponScriptsTest, ATargetTooFarIsNotAttacked) {
	registerWeapon(std::to_string(WEAPON_WAND), wandId, onUse("write('call')"));
	const auto wand = wear(wandId);
	EXPECT_TRUE(attack(wand, addMonster(4, 4)));
	EXPECT_FALSE(attack(wand, addMonster(5, 0)));
	EXPECT_EQ(1U, takeTexts().size());
}

TEST_F(WeaponScriptsTest, OnlyTheVocationsOfTheWeaponUseIt) {
	VocationData knight;
	knight.name = "Knight";
	g_vocations().replaceAll({ { 1, knight } });
	ASSERT_TRUE(player()->setVocation(1));
	const auto star = wear(starId);
	for (const auto &[vocations, answer] : std::initializer_list<std::pair<std::string, bool>> {
			 { "", true },
			 { "weapon:vocation('knight')", true },
			 { "weapon:vocation('Nobody') weapon:vocation('Knight')", true },
			 { "weapon:vocation('Nobody')", false },
		 }) {
		registerStar(true, onUse("") + vocations);
		EXPECT_EQ(answer, attack(star)) << vocations;
	}
}

TEST_F(WeaponScriptsTest, ALevelThatIsTooLowTakesHalfOfTheDamage) {
	watchDamage(target());
	const auto wand = wear(wandId);
	const std::string settings = "weapon:damage(100) weapon:element('fire') weapon:wieldUnproperly(true) ";
	for (const auto &[requirements, damage] : std::initializer_list<std::pair<std::string, int32_t>> {
			 { "", 100 },
			 { "weapon:level(500)", 50 },
			 { "weapon:magicLevel(50)", 50 },
			 { "weapon:level(500) weapon:magicLevel(50)", 25 },
		 }) {
		registerWeapon(std::to_string(WEAPON_WAND), wandId, settings + requirements);
		EXPECT_TRUE(attack(wand)) << requirements;
		EXPECT_EQ((Texts { fmt::format("{} 0", damage) }), takeTexts()) << requirements;
	}
}

TEST_F(WeaponScriptsTest, TheBowAndTheAmmunitionTakeTheirHalves) {
	const auto useOf = [this](const std::string &bow, const std::string &arrow) {
		registerWeapon(std::to_string(WEAPON_DISTANCE), bowId, bow);
		registerWeapon(std::to_string(WEAPON_AMMO), arrowId, "weapon:hitChance(100) " + onUse("write('call')") + arrow);
	};
	const auto arrows = wearBow(10);
	ASSERT_EQ(arrows, player()->getWeapon());
	useOf("", "");
	EXPECT_TRUE(attack(arrows, addMonster(6, 0))) << "the range is the one of the bow";
	useOf("weapon:level(500)", "");
	EXPECT_FALSE(attack(arrows));
	useOf("weapon:mana(501)", "");
	EXPECT_FALSE(attack(arrows));
	useOf("weapon:mana(500)", "weapon:mana(10)");
	EXPECT_TRUE(attack(arrows));
	EXPECT_EQ(490U, player()->getMana()) << "the bow only asks for its mana";
	EXPECT_EQ(2U, takeTexts().size());
}

TEST_F(WeaponScriptsTest, TheBowGivesItsHitChance) {
	registerWeapon(std::to_string(WEAPON_AMMO), arrowId, onUse("local _, variant = ... write(variant.type)") + "weapon:maxHitChance(0)");
	const auto arrows = wearBow(10);
	EXPECT_TRUE(attack(arrows));
	Item::items.getItemType(bowId).hitChance = 100;
	EXPECT_TRUE(attack(arrows));
	EXPECT_EQ((Texts { std::to_string(VARIANT_TARGETPOSITION), std::to_string(VARIANT_NUMBER) }), takeTexts());
}

TEST_F(WeaponScriptsTest, APerfectShotAlwaysHits) {
	registerStar(false, onUse("local _, variant = ... write(variant.type)"));
	const auto star = wear(starId);
	const auto ring = wearWithCharges(ringId, CONST_SLOT_RING, 5);
	auto &abilities = Item::items.getItemType(ringId).getAbilities();
	abilities.perfectShotDamage = 20;
	const auto distant = addMonster(3, 1);
	for (const uint8_t range : { 3, 1, 2 }) {
		abilities.perfectShotRange = range;
		EXPECT_TRUE(attack(star, distant));
	}
	const auto hit = std::to_string(VARIANT_NUMBER);
	EXPECT_EQ((Texts { hit, hit, std::to_string(VARIANT_TARGETPOSITION) }), takeTexts()) << "each axis has its own distance";
	EXPECT_EQ(5, ring->getCharges()) << "to ask for it is free";
}

TEST_F(WeaponScriptsTest, OnlyAMissThatIsFarDrawsItsPlace) {
	registerStar(false, onUse(""));
	const auto star = wear(starId);
	const auto distant = addMonster(4, 0);
	const auto countsOneNumber = [this, &star](const std::shared_ptr<Creature> &creature) {
		auto expected = getRandomGenerator();
		EXPECT_TRUE(attack(star, creature));
		const auto after = std::exchange(getRandomGenerator(), expected);
		(void)uniform_random(1, 100);
		return getRandomGenerator() == after;
	};
	EXPECT_TRUE(countsOneNumber(target()));
	EXPECT_FALSE(countsOneNumber(distant));
}

TEST_F(WeaponScriptsTest, AMissLandsAroundTheTarget) {
	registerStar(false, onUse("local _, variant = ... write(variant.pos.x, variant.pos.y)"));
	const auto star = wear(starId);
	const auto distant = addMonster(4, 0);
	const auto other = tileAt(5, 1);
	const auto text = [](const Position &position) {
		return fmt::format("{} {}", position.x, position.y);
	};
	std::set<std::string, std::less<>> places;
	for (int i = 0; i < 100; ++i) {
		EXPECT_TRUE(attack(star, distant));
		places.insert(takeTexts().at(0));
	}
	EXPECT_EQ((std::set<std::string, std::less<>> { text(distant->getPosition()), text(other->getPosition()) }), places);
}

// The cleave

TEST_F(WeaponScriptsTest, ACleaveHitsBothSidesBeforeTheTarget) {
	auto &type = Item::items.getItemType(swordId);
	type.attack = 40;
	type.getAbilities().cleavePercent = 50;
	registerWeapon(std::to_string(WEAPON_SWORD), swordId, "");
	const auto below = addMonster(1, 1, "Below");
	const auto above = addMonster(1, -1, "Above");
	const auto behind = addMonster(2, 0, "Behind");
	run("local event = CreatureEvent('Order') event:type('healthchange') event:onHealthChange(function(creature, attacker, first, kind, second) "
	    "write(creature) return 0, kind, 0, 0 end) event:register()");
	for (const auto &monster : { below, above, behind, target() }) {
		EXPECT_TRUE(monster->registerCreatureEvent("Order"));
	}
	EXPECT_TRUE(attack(wear(swordId)));
	const auto text = [](const std::shared_ptr<Monster> &monster) {
		return "Monster:" + monster->getName();
	};
	EXPECT_EQ((Texts { text(below), text(above), text(target()) }), takeTexts());
}

TEST_F(WeaponScriptsTest, ACleaveSkipsWhoLeft) {
	auto &type = Item::items.getItemType(swordId);
	type.attack = 40;
	type.getAbilities().cleavePercent = 100;
	registerWeapon(std::to_string(WEAPON_SWORD), swordId, "");
	const auto sword = wear(swordId);
	watchDamage(target(), "act()");

	// The last one that enters a tile is the first one there.
	const auto moved = addMonster(1, 1);
	const auto removed = addMonster(1, 1);
	const auto first = addMonster(1, 1);
	for (const auto &monster : { moved, removed, first }) {
		EXPECT_TRUE(monster->registerCreatureEvent("Watch"));
	}
	setAction([this, moved, removed, first] {
		if (first->isRemoved()) {
			return;
		}
		EXPECT_TRUE(g_game().removeCreature(removed));
		tileAt(1, 1)->removeCreature(moved);
		tileAt(9, 9)->internalAddThing(moved);
		EXPECT_TRUE(g_game().removeCreature(first));
	});
	EXPECT_TRUE(attack(sword));
	EXPECT_EQ(2U, takeTexts().size()) << "the first one and the target";
}

TEST_F(WeaponScriptsTest, ACleaveTakesAChargeOfEachItem) {
	registerWeapon(std::to_string(WEAPON_SWORD), swordId, onUse(""));
	const auto sword = wear(swordId);
	EXPECT_EQ(0, player()->getCleavePercent());

	Item::items.getItemType(ringId).getAbilities().cleavePercent = 10;
	Item::items.getItemType(helmetId).getAbilities().cleavePercent = 5;
	const auto ring = wearWithCharges(ringId, CONST_SLOT_RING, 5);
	EXPECT_EQ(10, player()->getCleavePercent());
	const auto helmet = wear(helmetId, CONST_SLOT_HEAD);
	EXPECT_EQ(15, player()->getCleavePercent());
	EXPECT_EQ(5, ring->getCharges());

	EXPECT_TRUE(attack(sword));
	EXPECT_EQ(4, ring->getCharges()) << "also when there is nobody at the sides";
	EXPECT_EQ(0, helmet->getCharges());
	EXPECT_EQ(15, player()->getCleavePercent());
}

TEST_F(WeaponScriptsTest, TheChargesAreTakenAfterTheSum) {
	auto &ringAbilities = Item::items.getItemType(ringId).getAbilities();
	auto &helmetAbilities = Item::items.getItemType(helmetId).getAbilities();
	const auto setBonuses = [](Abilities &abilities, int32_t bonus) {
		abilities.cleavePercent = bonus;
		abilities.perfectShotDamage = bonus;
		abilities.perfectShotRange = 3;
	};
	const auto helmet = wearWithCharges(helmetId, CONST_SLOT_HEAD, 5);
	wear(ringId, CONST_SLOT_RING);

	// The helmet comes before the ring. Its script runs when it loses a charge, and takes the bonus of the ring.
	MoveEventFunctions::init(g_luaEnvironment().getLuaState());
	run(fmt::format("local event = MoveEvent() event:type('deequip') event:id({}) event:onDeEquip(function() act() return true end) event:register()", helmetId));
	setAction([&ringAbilities, &setBonuses] {
		setBonuses(ringAbilities, 0);
	});

	setBonuses(helmetAbilities, 5);
	setBonuses(ringAbilities, 10);
	EXPECT_EQ(15, player()->getCleavePercent(true));
	EXPECT_EQ(5, player()->getCleavePercent());
	setBonuses(ringAbilities, 10);
	EXPECT_EQ(15, player()->getPerfectShotDamage(3, true));
	EXPECT_EQ(5, player()->getPerfectShotDamage(3));
	EXPECT_EQ(3, helmet->getCharges());
	g_moveEvents().clearScripts();
}

TEST_F(WeaponScriptsTest, ThePerfectShotOfAllTheItems) {
	auto &ringAbilities = Item::items.getItemType(ringId).getAbilities();
	ringAbilities.perfectShotDamage = 20;
	ringAbilities.perfectShotRange = 3;
	auto &helmetAbilities = Item::items.getItemType(helmetId).getAbilities();
	helmetAbilities.perfectShotDamage = 7;
	helmetAbilities.perfectShotRange = 3;
	EXPECT_EQ(0, player()->getPerfectShotDamage(3));
	const auto ring = wearWithCharges(ringId, CONST_SLOT_RING, 5);
	EXPECT_EQ(20, player()->getPerfectShotDamage(3, true));
	EXPECT_EQ(0, player()->getPerfectShotDamage(2, true));
	EXPECT_EQ(4, ring->getCharges());
	const auto helmet = wearWithCharges(helmetId, CONST_SLOT_HEAD, 2);
	EXPECT_EQ(27, player()->getPerfectShotDamage(3, true));
	EXPECT_EQ(3, ring->getCharges());
	EXPECT_EQ(1, helmet->getCharges());

	// An item without a range gives nothing, also at the distance zero.
	ringAbilities.perfectShotRange = 0;
	EXPECT_EQ(0, player()->getPerfectShotDamage(0, true));
}

// The damage

TEST_F(WeaponScriptsTest, TheElementTakesItsShare) {
	auto &type = Item::items.getItemType(swordId);
	type.attack = 30;
	type.getAbilities().elementType = COMBAT_FIREDAMAGE;
	type.getAbilities().elementDamage = 10;
	registerWeapon(std::to_string(WEAPON_SWORD), swordId, "");
	watchDamage(target());
	const auto sword = wear(swordId);
	const auto weapon = g_weapons().getWeapon(sword);

	// Skill 10, level 1 and 40 of attack: 0.085 * 40 * 10.
	EXPECT_EQ(-34, weapon->getWeaponDamage(player(), target(), sword, true));

	// Each part loses its own decimals, so the whole damage is not always the sum.
	Texts possible;
	for (int32_t total = 0; total <= 34; ++total) {
		possible.push_back(fmt::format("{} {}", total * 30 / 40, total * 10 / 40));
	}
	// With more attacks the skill would advance.
	for (int i = 0; i < 8; ++i) {
		EXPECT_TRUE(attack(sword));
	}
	const auto damages = takeTexts();
	EXPECT_FALSE(damages.empty());
	for (const auto &text : damages) {
		EXPECT_TRUE(std::ranges::find(possible, text) != possible.end()) << text;
	}
}

// The registry

TEST_F(WeaponScriptsTest, TheLastWeaponOfAnItemWins) {
	registerStar(true, onUse("write('first')"));
	registerStar(true, onUse("write('second')"));
	EXPECT_TRUE(attack(wear(starId)));
	EXPECT_EQ((Texts { "second" }), takeTexts());
}

TEST_F(WeaponScriptsTest, ReadingTheItemsAgainKeepsTheWeaponsOfTheScripts) {
	registerStar(true, "weapon:level(80)");
	const auto fromXml = std::make_shared<WeaponMelee>();
	fromXml->setID(swordId);
	fromXml->setWeaponType(WEAPON_SWORD);
	fromXml->setRequiredLevel(30);
	fromXml->setWieldInfo(WIELDINFO_LEVEL);
	EXPECT_TRUE(g_weapons().registerLuaEvent(fromXml, true));

	g_weapons().clear(true);
	EXPECT_EQ(nullptr, g_weapons().getWeapon(std::make_shared<Item>(swordId)));
	EXPECT_NE(nullptr, g_weapons().getWeapon(std::make_shared<Item>(starId)));

	EXPECT_TRUE(g_weapons().registerLuaEvent(fromXml, true));
	Items readAgain;
	readAgain.getItems().resize(lastId + 1);
	for (uint16_t id = 0; id <= lastId; ++id) {
		readAgain.getItemType(id).id = id;
	}
	g_weapons().restoreLuaWeapons(readAgain);
	const auto &star = readAgain.getItemType(starId);
	EXPECT_EQ(WEAPON_MISSILE, star.weaponType);
	EXPECT_EQ(80U, star.minReqLevel);
	EXPECT_EQ(WIELDINFO_LEVEL, star.wieldInfo);
	EXPECT_EQ(0U, readAgain.getItemType(swordId).minReqLevel) << "items.xml registers its own again";

	g_weapons().clear();
	EXPECT_EQ(nullptr, g_weapons().getWeapon(std::make_shared<Item>(starId)));
}

TEST_F(WeaponScriptsTest, TheScriptsAndItemsXmlGiveTheSameItem) {
	pugi::xml_document document;
	ASSERT_TRUE(document.load_string(R"(
		<attribute key="script" value="weapon">
			<attribute key="weaponType" value="wand"/>
			<attribute key="wandType" value="fire"/>
			<attribute key="fromDamage" value="20"/>
			<attribute key="toDamage" value="40"/>
			<attribute key="level" value="13"/>
			<attribute key="vocation" value="Sorcerer;true"/>
		</attribute>)"));
	const auto node = document.first_child();
	ItemParse::initParse("script", node, node.attribute("value"), Item::items.getItemType(wandId));
	registerWeapon(std::to_string(WEAPON_WAND), ringId, "weapon:element('fire') weapon:damage(20, 40) weapon:level(13) weapon:vocation('Sorcerer', true)");

	const auto &fromXml = Item::items.getItemType(wandId);
	const auto &fromScript = Item::items.getItemType(ringId);
	EXPECT_EQ(WEAPON_WAND, fromXml.weaponType);
	EXPECT_EQ(COMBAT_FIREDAMAGE, fromXml.combatType);
	EXPECT_EQ(30, fromXml.maxHitChance);
	EXPECT_EQ(13U, fromXml.minReqLevel);
	EXPECT_EQ("sorcerers", fromXml.vocationString);
	EXPECT_EQ(fromXml.weaponType, fromScript.weaponType);
	EXPECT_EQ(fromXml.combatType, fromScript.combatType);
	EXPECT_EQ(fromXml.maxHitChance, fromScript.maxHitChance);
	EXPECT_EQ(fromXml.minReqLevel, fromScript.minReqLevel);
	EXPECT_EQ(fromXml.vocationString, fromScript.vocationString);
	EXPECT_TRUE(g_weapons().getWeapon(std::make_shared<Item>(wandId))->isFromXML());
	EXPECT_FALSE(g_weapons().getWeapon(std::make_shared<Item>(ringId))->isFromXML());
}
