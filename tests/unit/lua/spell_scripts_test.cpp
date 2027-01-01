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
#include "creatures/combat/spells.hpp"
#include "creatures/conditions/condition.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "game/game.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lua/creature/actions.hpp"
#include "lua/global/lua_variant.hpp"
#include "server/network/message/outputmessage.hpp"
#include "server/network/protocol/protocolgame.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <filesystem>
	#include <fstream>
	#include <random>
#endif

/// Casts real spells with scripts. The player has no client, so the tests see what a cast does and costs, but not its effects.
class SpellScriptsTest : public ScriptEventsTest {
protected:
	static constexpr uint16_t groundId = 1;
	static constexpr uint16_t runeId = 2;

	void SetUp() override {
		ScriptEventsTest::SetUp();
		UPDATE_OTSYS_TIME();
		m_previousConfig = g_configManager().getConfigFileLua();
		m_config = std::filesystem::current_path() / fmt::format("canary_spell_test_{:08x}.lua", std::random_device {}());
		std::ofstream(m_config) << "toggleLearnSpells = false\n";
		(void)g_configManager().setConfigFileLua(m_config.string());
		ASSERT_TRUE(g_configManager().reload());

		std::vector<ItemType> types(runeId + 1);
		for (uint16_t id = 0; id <= runeId; ++id) {
			types[id].id = id;
			types[id].movable = true;
		}
		types[groundId].group = ITEM_GROUP_GROUND;
		types[runeId].name = "rune";
		m_otherTypes = std::exchange(Item::items.getItems(), std::move(types));

		g_spells().clear();
		g_vocations().replaceAll({ { 1, VocationData {} } });
		++s_row;
		m_player = createPlayer("Hero");
		m_player->setGroup(std::make_shared<Group>());
		ASSERT_TRUE(m_player->setVocation(1));
		tileAt(0)->internalAddThing(m_player);
		m_player->setVarStats(STAT_MAXMANAPOINTS, 500);
		m_player->changeMana(500);
		m_player->changeSoul(50);
	}

	void TearDown() override {
		setAction(nullptr);
		g_spells().clear();
		// SetUp stops before the player when it cannot load the configuration.
		if (m_player) {
			if (const auto &tile = m_player->getTile()) {
				tile->removeCreature(m_player);
			}
			m_player.reset();
			Item::items.getItems() = std::move(m_otherTypes);
		}
		(void)g_configManager().setConfigFileLua(m_previousConfig);
		std::filesystem::remove(m_config);
		ScriptEventsTest::TearDown();
	}

	static Position at(int32_t x) {
		return Position(static_cast<uint16_t>(5000 + x), static_cast<uint16_t>(5000 + s_row * 20), 7);
	}
	static std::shared_ptr<Tile> tileAt(int32_t x) {
		const auto tile = g_game().map.getOrCreateTile(at(x), true);
		if (!tile->getGround()) {
			tile->setGround(std::make_shared<Item>(groundId));
		}
		return tile;
	}

	/// The script writes what it received in the variant and answers.
	template <typename T>
	void giveScript(const std::shared_ptr<T> &spell, bool answer = true) const {
		pushFunction(fmt::format("local creature, var = ... act() write(var.type, var.number or var.string or var.pos.x) return {}", answer));
		EXPECT_TRUE(spell->loadScriptId());
		lua_settop(g_luaEnvironment().getLuaState(), 0);
	}

	std::shared_ptr<InstantSpell> addInstant(const std::string &words, bool answer = true) const {
		const auto spell = std::make_shared<InstantSpell>();
		spell->setWords(words);
		spell->setName("spell " + words);
		spell->setAggressive(false);
		giveScript(spell, answer);
		EXPECT_TRUE(g_spells().registerInstantLuaEvent(spell));
		return spell;
	}

	/// Returns what the player says, or an empty text when nothing is said.
	std::pair<TalkActionResult_t, std::string> say(std::string text) const {
		const auto result = g_spells().playerSaySpell(m_player, text, nullptr);
		return { result, text };
	}

	/// The values of a variant, as the script writes them.
	static std::string received(LuaVariantType_t type, const std::string &value) {
		return fmt::format("{} {}", static_cast<int>(type), value);
	}

	[[nodiscard]] const std::shared_ptr<Player> &player() const {
		return m_player;
	}

private:
	inline static uint16_t s_row = 0;
	std::shared_ptr<Player> m_player;
	std::vector<ItemType> m_otherTypes;
	std::filesystem::path m_config;
	std::string m_previousConfig;
};

TEST_F(SpellScriptsTest, TheLongestWordsWinAndARefusedRestIsChat) {
	const auto shortSpell = addInstant("utevo");
	const auto longSpell = addInstant("utevo lux");

	EXPECT_EQ(longSpell, g_spells().getInstantSpell("UTEVO LUX"));
	EXPECT_EQ(shortSpell, g_spells().getInstantSpell("utevo"));
	EXPECT_EQ(nullptr, g_spells().getInstantSpell("utevo lux x"));
	EXPECT_EQ(nullptr, g_spells().getInstantSpell("utevox"));
	EXPECT_EQ(std::pair(TALKACTION_CONTINUE, std::string(" hello ")), say(" hello "));
	EXPECT_EQ(std::pair(TALKACTION_BREAK, std::string("utevo lux")), say("  Utevo Lux "));
}

TEST_F(SpellScriptsTest, FearStopsTheSpellsAndNotTheChat) {
	addInstant("exura");
	addInstant("exura sio")->setHasParam(true);
	ASSERT_TRUE(player()->addCondition(Condition::create(CONDITION_FEARED, { .source = CONDITIONID_COMBAT, .duration = 5000 })));

	EXPECT_EQ(std::pair(TALKACTION_CONTINUE, std::string("help me")), say("help me"));
	EXPECT_EQ(TALKACTION_CONTINUE, say("exura sio two words").first);
	EXPECT_EQ(TALKACTION_FAILED, say("exura").first);
	EXPECT_EQ(TALKACTION_FAILED, say("exura sio Friend").first);
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(SpellScriptsTest, TooManyCharactersOutsideStopTheSpellsAndNotTheChat) {
	addInstant("exura");
	std::ofstream(g_configManager().getConfigFileLua(), std::ios::app) << "maxPlayersOnlinePerAccount = 2\nmaxPlayersOutsidePZPerAccount = 0\n";
	ASSERT_TRUE(g_configManager().reload());
	// The account is not in the repository, so it has no other characters, and the limit of none is already reached.
	(void)player()->setAccount(1);
	ASSERT_NE(nullptr, player()->getAccount());

	EXPECT_EQ(TALKACTION_CONTINUE, say("help").first);
	EXPECT_EQ(TALKACTION_FAILED, say("exura").first);
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(SpellScriptsTest, TheParameterGoesToTheScriptAndToTheWords) {
	addInstant("exani hur")->setHasParam(true);

	EXPECT_EQ(std::pair(TALKACTION_BREAK, std::string("exani hur \"up\"")), say("exani hur up"));
	EXPECT_EQ(std::vector<std::string> { received(VARIANT_STRING, "up") }, takeTexts());
	EXPECT_EQ(TALKACTION_CONTINUE, say("exani hur up now").first);
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(SpellScriptsTest, ARefusedCastCostsNothingAndTheFlagsComeFirst) {
	const auto spell = addInstant("exura");
	spell->setLevel(100);
	spell->setMana(1000);

	EXPECT_EQ(TALKACTION_FAILED, say("exura").first);
	EXPECT_TRUE(takeTexts().empty());
	EXPECT_EQ(500U, player()->getMana());

	player()->setFlag(PlayerFlags_t::IgnoreSpellCheck);
	player()->setFlag(PlayerFlags_t::HasInfiniteMana);
	EXPECT_EQ(TALKACTION_BREAK, say("exura").first);
	EXPECT_EQ(1U, takeTexts().size());

	player()->setFlag(PlayerFlags_t::CannotUseSpells);
	EXPECT_EQ(TALKACTION_FAILED, say("exura").first);
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(SpellScriptsTest, AVocationOrALearnedSpellIsAskedFor) {
	const auto spell = addInstant("exori");
	spell->addVocMap(2, true);
	EXPECT_EQ(TALKACTION_FAILED, say("exori").first);
	// The flag only says if the vocation is shown.
	spell->addVocMap(1, false);
	EXPECT_EQ(TALKACTION_BREAK, say("exori").first);

	const auto learned = addInstant("exori gran");
	learned->setNeedLearn(true);
	learned->setSpellId(5);
	learned->setGroup(SPELLGROUP_HEALING);
	EXPECT_EQ(TALKACTION_FAILED, say("exori gran").first);
	player()->learnInstantSpell("Spell Exori Gran");
	EXPECT_EQ(TALKACTION_BREAK, say("exori gran").first);
}

TEST_F(SpellScriptsTest, BelowAnotherPlayerWithoutPvpOnlySpellsOnTheCasterWork) {
	const auto previousType = g_game().getWorldType();
	g_game().setWorldType(WORLD_TYPE_NO_PVP);
	// The first to arrive is the first on the stack.
	const auto first = createPlayer("First");
	first->setGroup(std::make_shared<Group>());
	ASSERT_TRUE(first->setVocation(1));
	// Without cooldowns only the place on the stack can refuse the casts below.
	player()->setFlag(PlayerFlags_t::HasNoExhaustion);
	tileAt(0)->removeCreature(player());
	tileAt(0)->internalAddThing(first);
	tileAt(0)->internalAddThing(player());
	ASSERT_FALSE(player()->isFirstOnStack());

	const auto healing = addInstant("exura");
	healing->setSelfTarget(true);
	healing->setMana(40);
	EXPECT_EQ(TALKACTION_BREAK, say("exura").first);
	EXPECT_EQ(460U, player()->getMana());

	const auto aggressive = addInstant("exevo mas san");
	aggressive->setSelfTarget(true);
	aggressive->setAggressive(true);
	EXPECT_EQ(TALKACTION_FAILED, say("exevo mas san").first);
	addInstant("exura gran mas res");
	EXPECT_EQ(TALKACTION_FAILED, say("exura gran mas res").first);

	// An area is refused during the cast, and the script is told.
	auto area = std::make_unique<AreaCombat>();
	area->setupArea(1);
	Combat combat;
	combat.setArea(area);
	combat.setParam(COMBAT_PARAM_AGGRESSIVE, 0);
	combat.setInstantSpellName("Heal Party");
	EXPECT_FALSE(combat.doCombat(player(), player()->getPosition()));
	EXPECT_TRUE(combat.doCombat(first, first->getPosition()));

	tileAt(0)->removeCreature(first);
	EXPECT_TRUE(player()->isFirstOnStack());
	EXPECT_TRUE(combat.doCombat(player(), player()->getPosition()));
	g_game().setWorldType(previousType);
}

TEST_F(SpellScriptsTest, ACooldownDoesNotChangeThePlaceOnTheStack) {
	const auto previousType = g_game().getWorldType();
	g_game().setWorldType(WORLD_TYPE_NO_PVP);
	// The spells that make runes have no id, so their cooldown has the id 0.
	addInstant("adori mas frigo")->setGroup(SPELLGROUP_SUPPORT);
	const auto attack = addInstant("exevo frigo hur");
	attack->setGroup(SPELLGROUP_ATTACK);
	attack->setSpellId(121);
	attack->setAggressive(true);

	EXPECT_EQ(TALKACTION_BREAK, say("adori mas frigo").first);
	ASSERT_TRUE(player()->hasCondition(CONDITION_SPELLCOOLDOWN));
	EXPECT_TRUE(player()->isFirstOnStack());
	EXPECT_EQ(TALKACTION_BREAK, say("exevo frigo hur").first);
	g_game().setWorldType(previousType);
}

TEST_F(SpellScriptsTest, TheSpellOfAPairStartsTheCooldownOfTheOther) {
	const auto terra = addInstant("terra");
	terra->setName("Terra Burst");
	terra->setSpellId(901);
	const auto ice = addInstant("ice");
	ice->setName("Ice Burst");
	ice->setSpellId(902);

	EXPECT_EQ(TALKACTION_BREAK, say("terra").first);
	EXPECT_TRUE(player()->hasCondition(CONDITION_SPELLCOOLDOWN, 901));
	EXPECT_TRUE(player()->hasCondition(CONDITION_SPELLCOOLDOWN, 902));
}

TEST_F(SpellScriptsTest, ACastWithoutChecksHasNoCosts) {
	const auto spell = addInstant("monster");
	spell->setLevel(100);
	spell->setMana(40);

	EXPECT_TRUE(spell->castSpell(player()));
	EXPECT_EQ(std::vector<std::string> { received(VARIANT_POSITION, std::to_string(at(0).x)) }, takeTexts());
	EXPECT_EQ(500U, player()->getMana());
	EXPECT_FALSE(player()->hasCondition(CONDITION_SPELLCOOLDOWN, 0));
}

TEST_F(SpellScriptsTest, EachAimGivesItsVariant) {
	const auto self = addInstant("self");
	self->setSelfTarget(true);
	const auto ahead = addInstant("ahead");
	const auto creature = addInstant("creature");
	creature->setNeedTarget(true);
	const auto direction = addInstant("direction");
	direction->setNeedCasterTargetOrDirection(true);
	direction->setNeedDirection(true);
	const auto optional = addInstant("optional");
	optional->setOptionalTarget(true);
	player()->setFlag(PlayerFlags_t::HasNoExhaustion);
	const auto facing = getNextPosition(player()->getDirection(), at(0));
	(void)g_game().map.getOrCreateTile(facing, true);

	EXPECT_EQ(TALKACTION_BREAK, say("self").first);
	EXPECT_EQ(TALKACTION_BREAK, say("ahead").first);
	EXPECT_EQ(TALKACTION_BREAK, say("direction").first);
	EXPECT_EQ(TALKACTION_BREAK, say("optional").first);
	EXPECT_EQ(TALKACTION_FAILED, say("creature").first);
	const std::vector<std::string> expected {
		received(VARIANT_NUMBER, std::to_string(player()->getID())),
		received(VARIANT_POSITION, std::to_string(at(0).x)),
		received(VARIANT_POSITION, std::to_string(facing.x)),
		received(VARIANT_POSITION, std::to_string(at(0).x)),
	};
	EXPECT_EQ(expected, takeTexts());
}

TEST_F(SpellScriptsTest, ASpellAtAStaffMemberAnswersAsIfTheNameWereOffline) {
	const auto spell = addInstant("heal friend");
	spell->setHasParam(true);
	spell->setNeedTarget(true);
	const auto staffGroup = std::make_shared<Group>();
	staffGroup->access = true;
	const auto staff = createPlayer("Hidden");
	staff->setID();
	staff->setGroup(staffGroup);
	g_game().addPlayer(staff);

	// What the client of a new player receives for the spell.
	const auto answer = [this](std::string text) {
		const auto caster = std::make_shared<Player>(std::make_shared<ProtocolGame>(nullptr));
		caster->setName("Caster");
		caster->setGroup(std::make_shared<Group>());
		EXPECT_TRUE(caster->setVocation(1));
		const auto tile = tileAt(1);
		tile->internalAddThing(caster);
		(void)std::exchange(caster->getClient()->getCurrentBuffer(), nullptr);
		EXPECT_EQ(TALKACTION_FAILED, g_spells().playerSaySpell(caster, text, nullptr));
		const auto message = std::exchange(caster->getClient()->getCurrentBuffer(), nullptr);
		tile->removeCreature(caster);
		return message ? std::string(reinterpret_cast<const char*>(message->getBuffer()), message->getLength() + NetworkMessage::INITIAL_BUFFER_POSITION) : std::string();
	};
	const auto offline = answer("heal friend \"Nobody\"");
	const auto hidden = answer("heal friend \"Hidden\"");
	g_game().removePlayer(staff);

	EXPECT_NE(std::string::npos, offline.find(getReturnMessage(RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE)));
	EXPECT_EQ(offline, hidden);
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(SpellScriptsTest, TheScriptCanAskForTheTargetOfItsCast) {
	addInstant("self")->setSelfTarget(true);
	// The first cast of a player has the token 1, and a token is used once.
	std::optional<uint32_t> target;
	std::optional<uint32_t> again;
	setAction([&] {
		target = player()->consumeHomingMissileRoll(1);
		again = player()->consumeHomingMissileRoll(1);
	});

	EXPECT_EQ(TALKACTION_BREAK, say("self").first);
	EXPECT_EQ(std::optional(player()->getID()), target);
	EXPECT_EQ(std::nullopt, again);
}

TEST_F(SpellScriptsTest, TheLevelThatTheSpellAsksForIsEnough) {
	const auto spell = addInstant("level");
	spell->setLevel(player()->getLevel());
	EXPECT_EQ(TALKACTION_BREAK, say("level").first);

	const auto higher = addInstant("higher");
	higher->setLevel(player()->getLevel() + 1);
	higher->setSpellId(3);
	higher->setGroup(SPELLGROUP_HEALING);
	EXPECT_EQ(TALKACTION_FAILED, say("higher").first);
}

TEST_F(SpellScriptsTest, OnlyASuccessfulScriptIsPaid) {
	const auto refused = addInstant("refused", false);
	refused->setMana(40);
	const auto cast = addInstant("cast");
	cast->setMana(40);
	cast->setSoulCost(3);
	cast->setSpellId(900);
	cast->setGroup(SPELLGROUP_HEALING);

	EXPECT_EQ(TALKACTION_FAILED, say("refused").first);
	EXPECT_EQ(500U, player()->getMana());
	EXPECT_FALSE(player()->hasCondition(CONDITION_SPELLCOOLDOWN, 0));

	EXPECT_EQ(TALKACTION_BREAK, say("cast").first);
	EXPECT_EQ(460U, player()->getMana());
	EXPECT_EQ(47, player()->getSoul());
	EXPECT_TRUE(player()->hasCondition(CONDITION_SPELLCOOLDOWN, 900));
	EXPECT_TRUE(player()->hasCondition(CONDITION_SPELLGROUPCOOLDOWN, SPELLGROUP_HEALING));
	EXPECT_EQ(TALKACTION_FAILED, say("cast").first);
	EXPECT_EQ(460U, player()->getMana());
}

TEST_F(SpellScriptsTest, ARuneTargetsTheUsedCreatureAndIsPaid) {
	const auto rune = std::make_shared<RuneSpell>();
	rune->setRuneItemId(runeId);
	rune->setName("test rune");
	rune->setAggressive(false);
	rune->setNeedTarget(true);
	rune->setMana(10);
	giveScript(rune);
	ASSERT_TRUE(g_spells().registerRuneLuaEvent(rune));
	const auto item = std::make_shared<Item>(runeId);

	EXPECT_TRUE(g_actions().useItemEx(player(), at(0), at(0), 0, item, false, player()));
	EXPECT_EQ(std::vector<std::string> { received(VARIANT_NUMBER, std::to_string(player()->getID())) }, takeTexts());
	EXPECT_EQ(490U, player()->getMana());
}

TEST_F(SpellScriptsTest, ARuneForAFreePlaceCanBeUsedOnACreatureThatIsThere) {
	const auto rune = std::make_shared<RuneSpell>();
	rune->setRuneItemId(runeId);
	rune->setName("test rune");
	rune->setAggressive(false);
	rune->setBlockingSolid(true);
	giveScript(rune);
	ASSERT_TRUE(g_spells().registerRuneLuaEvent(rune));
	const auto item = std::make_shared<Item>(runeId);
	player()->setFlag(PlayerFlags_t::HasNoExhaustion);
	tileAt(0)->setFlag(TILESTATE_BLOCKSOLID);
	tileAt(1)->setFlag(TILESTATE_BLOCKSOLID);

	EXPECT_TRUE(g_actions().useItemEx(player(), at(0), at(0), 0, item, false, player()));
	EXPECT_EQ(1U, takeTexts().size());
	EXPECT_TRUE(rune->executeUse(player(), item, at(0), player(), at(0), false));
	EXPECT_EQ(1U, takeTexts().size());
	EXPECT_FALSE(rune->executeUse(player(), item, at(0), nullptr, at(1), false));
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(SpellScriptsTest, EachHarmonyTakesTwoSecondsFromTheBuilders) {
	const auto builder = addInstant("builder");
	builder->setSpellId(5);
	builder->setCooldown(40000);
	builder->setMonkSpellType(MonkSpell_t::Builder);
	builder->setGroup(SPELLGROUP_HEALING);
	const auto spender = addInstant("spender");
	spender->setSpellId(6);
	spender->setMonkSpellType(MonkSpell_t::Spender);

	EXPECT_EQ(TALKACTION_BREAK, say("builder").first);
	EXPECT_EQ(1, player()->getHarmony());
	player()->setHarmony(3);
	EXPECT_EQ(TALKACTION_BREAK, say("spender").first);
	EXPECT_EQ(0, player()->getHarmony());
	const auto cooldown = player()->getCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_DEFAULT, 5);
	ASSERT_NE(nullptr, cooldown);
	EXPECT_EQ(34000, cooldown->getDuration());
}

TEST_F(SpellScriptsTest, WithoutHarmonyASpenderTakesNothingFromTheBuilders) {
	const auto builder = addInstant("builder");
	builder->setSpellId(5);
	builder->setCooldown(40000);
	builder->setMonkSpellType(MonkSpell_t::Builder);
	builder->setGroup(SPELLGROUP_HEALING);
	const auto spender = addInstant("spender");
	spender->setSpellId(6);
	spender->setMonkSpellType(MonkSpell_t::Spender);

	EXPECT_EQ(TALKACTION_BREAK, say("builder").first);
	// The virtue is the stance of this spell.
	const auto virtue = addInstant("virtue");
	virtue->setSpellId(274);
	virtue->setStanceSlot(StanceSlot_t::Standard);
	player()->setVirtue(Virtue_t::Harmony);
	ASSERT_EQ(Virtue_t::Harmony, player()->getVirtue());
	player()->setHarmony(0);
	EXPECT_EQ(TALKACTION_BREAK, say("spender").first);
	// The virtue still gives its point.
	EXPECT_EQ(1, player()->getHarmony());
	const auto cooldown = player()->getCondition(CONDITION_SPELLCOOLDOWN, CONDITIONID_DEFAULT, 5);
	ASSERT_NE(nullptr, cooldown);
	EXPECT_EQ(40000, cooldown->getDuration());
}

TEST_F(SpellScriptsTest, AScriptCanLoadTheSpellsAgainDuringItsCast) {
	addInstant("reload")->setMana(25);
	setAction([] { g_spells().clear(); });

	EXPECT_EQ(std::pair(TALKACTION_BREAK, std::string("reload")), say("reload"));
	EXPECT_EQ(475U, player()->getMana());
	EXPECT_EQ(nullptr, g_spells().getInstantSpell("reload"));
}

TEST_F(SpellScriptsTest, TheFirstByWordsWinsAndSettersReindex) {
	const auto second = addInstant("bbb");
	second->setName("Same");
	second->setSpellId(7);
	const auto first = addInstant("aaa");
	first->setName("sAmE");
	first->setSpellId(7);

	EXPECT_EQ(first, g_spells().getInstantSpellByName("same"));
	EXPECT_EQ(first, g_spells().getInstantSpellById(7));

	first->setName("Other");
	first->setSpellId(8);
	EXPECT_EQ(second, g_spells().getInstantSpellByName("same"));
	EXPECT_EQ(second, g_spells().getInstantSpellById(7));
	EXPECT_EQ(first, g_spells().getInstantSpellByName("OTHER"));
	EXPECT_EQ(first, g_spells().getInstantSpellById(8));

	EXPECT_FALSE(g_spells().registerInstantLuaEvent(first));
	EXPECT_EQ(1U, countLogs("warning", "Duplicate registered instant spell with words: aaa"));
}

TEST_F(SpellScriptsTest, RunesAreFoundByTheirCurrentId) {
	const auto rune = std::make_shared<RuneSpell>();
	rune->setRuneItemId(100);
	rune->setName("Fire Rune");
	ASSERT_TRUE(g_spells().registerRuneLuaEvent(rune));

	rune->setRuneItemId(200);
	EXPECT_EQ(rune, g_spells().getRuneSpell(100));
	EXPECT_EQ(rune, g_spells().getRuneSpell(200));
	EXPECT_EQ(rune, g_spells().getRuneSpellByName("fire rune"));
	EXPECT_EQ(rune, g_spells().getSpellByName("FIRE RUNE"));
}
