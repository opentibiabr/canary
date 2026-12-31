/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "creatures/players/grouping/party.hpp"
#include "game/zones/zone.hpp"
#include "items/containers/container.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lua/callbacks/events_callbacks.hpp"
#include "lua/functions/events/event_callback_functions.hpp"

using enum EventCallback_t;

// Raises the events with real functions of scripts. No event has a real object, so the scripts receive nil in its place.
class EventCallbacksTest : public ScriptEventsTest {
protected:
	void SetUp() override {
		ScriptEventsTest::SetUp();
		m_events = &g_callbacks();
	}

	[[nodiscard]] std::shared_ptr<EventCallback> create(EventCallback_t type, const std::string &body, const std::string &name = "callback", bool skipDuplicationCheck = true) const {
		auto callback = std::make_shared<EventCallback>(name, skipDuplicationCheck);
		callback->setType(type);
		pushFunction(body);
		EXPECT_TRUE(callback->loadFunction());
		return callback;
	}

	void add(EventCallback_t type, const std::string &body, int32_t priority = 0) const {
		const auto callback = create(type, body);
		callback->setPriority(priority);
		EXPECT_TRUE(m_events->addCallback(callback));
	}

	[[nodiscard]] bool turn() const {
		return m_events->checkCallback(playerOnTurn, m_player, DIRECTION_NORTH);
	}

	[[nodiscard]] ReturnValue targetCombat(const std::string &body) const {
		m_events->clear();
		add(creatureOnTargetCombat, body);
		return m_events->dispatchReturnValue(creatureOnTargetCombat, m_creature, m_creature);
	}

	[[nodiscard]] uint64_t loseExperience(const std::string &body, uint64_t experience) const {
		m_events->clear();
		add(playerOnLoseExperience, body);
		m_events->executeCallback(playerOnLoseExperience, m_player, std::ref(experience));
		return experience;
	}

	[[nodiscard]] static CombatDamage createDamage() {
		CombatDamage damage;
		damage.primary = { COMBAT_FIREDAMAGE, -100 };
		damage.secondary = { COMBAT_ICEDAMAGE, -10 };
		damage.origin = ORIGIN_SPELL;
		damage.lifeLeech = 3;
		return damage;
	}

	EventsCallbacks* m_events = nullptr;
	const std::shared_ptr<Player> m_player;
	const std::shared_ptr<Creature> m_creature;
};

// The lists

TEST_F(EventCallbacksTest, AnEventWithoutCallbacksAllowsAndChangesNothing) {
	uint64_t experience = 7;
	m_events->executeCallback(playerOnLoseExperience, m_player, std::ref(experience));
	EXPECT_EQ(7U, experience);
	EXPECT_TRUE(turn());
	EXPECT_EQ(RETURNVALUE_NOERROR, m_events->dispatchReturnValue(creatureOnTargetCombat, m_creature, m_creature));
	EXPECT_EQ(0U, getLogger().logCount());
}

TEST_F(EventCallbacksTest, ThePriorityDecidesTheOrder) {
	add(playerOnTurn, "write('1') return true", 0);
	add(playerOnTurn, "write('2') return true", -100);
	add(playerOnTurn, "write('3') return true", 100);
	add(playerOnTurn, "write('4') return true", 0);
	add(playerOnTurn, "write('5') return true", 100);
	add(playerOnWalk, "write('another event')", 1000);

	EXPECT_TRUE(turn());
	EXPECT_EQ((std::vector<std::string> { "3", "5", "1", "4", "2" }), takeTexts());
}

TEST_F(EventCallbacksTest, ThePriorityStaysInItsLimits) {
	EventCallback callback("callback", false);
	constexpr auto infinity = std::numeric_limits<lua_Number>::infinity();

	EXPECT_EQ(0, callback.getPriority());
	callback.setPriority(infinity);
	EXPECT_EQ(1000, callback.getPriority());
	callback.setPriority(std::numeric_limits<lua_Number>::quiet_NaN());
	EXPECT_EQ(1000, callback.getPriority());
	callback.setPriority(-infinity);
	EXPECT_EQ(-1000, callback.getPriority());
	callback.setPriority(7);
	EXPECT_EQ(7, callback.getPriority());
}

TEST_F(EventCallbacksTest, ANameIsUsedOnceForEachEvent) {
	EXPECT_TRUE(m_events->addCallback(create(playerOnTurn, "write('first') return true", "name", false)));
	EXPECT_FALSE(m_events->addCallback(create(playerOnTurn, "write('second') return true", "name", false)));
	EXPECT_TRUE(m_events->addCallback(create(playerOnTurn, "write('third') return true", "name", true)));
	EXPECT_TRUE(m_events->addCallback(create(playerOnWalk, "write('walk')", "name", false)));

	EXPECT_TRUE(turn());
	EXPECT_EQ((std::vector<std::string> { "first", "third" }), takeTexts());
	m_events->executeCallback(playerOnWalk, m_player, DIRECTION_NORTH);
	EXPECT_EQ((std::vector<std::string> { "walk" }), takeTexts());
}

TEST_F(EventCallbacksTest, AScriptRegistersWithTheFunctionsOfLua) {
	auto* L = g_luaEnvironment().getLuaState();
	EventCallbackFunctions::init(L);
	lua_register(L, "load", EventCallbackFunctions::luaEventCallbackLoad);

	EXPECT_EQ("true 50 true true", run("local c = EventCallback('Script') local t = c:type('playerOnTurn') c:priority(50) "
	                                   "local l = load(c, function() write('script') return true end) "
	                                   "return tostring(t) .. ' ' .. c:priority() .. ' ' .. tostring(l) .. ' ' .. tostring(c:register())"));
	// The report of an error asks the environment which script it is.
	ASSERT_TRUE(Lua::reserveScriptEnv());
	EXPECT_EQ("nil", run("local c = EventCallback('Script') c:type('playerOnTurn') load(c, function() end) return tostring((c:register()))"));
	Lua::resetScriptEnv();
	EXPECT_EQ(1U, countLogs("error", "EventCallback is duplicated for event with name: Script"));
	EXPECT_EQ("nil", run("local c = EventCallback('Empty') c:type('playerOnTurn') return tostring((c:register()))"));

	EXPECT_TRUE(turn());
	EXPECT_EQ((std::vector<std::string> { "script" }), takeTexts());
}

TEST_F(EventCallbacksTest, ACallbackThatLosesItsFunctionIsSkipped) {
	const auto callback = create(playerOnTurn, "return false");
	EXPECT_TRUE(m_events->addCallback(callback));
	add(playerOnTurn, "write('next') return true");
	EXPECT_FALSE(turn());

	auto* L = g_luaEnvironment().getLuaState();
	lua_pushnil(L);
	EXPECT_FALSE(callback->loadFunction());
	lua_pop(L, 1);
	EXPECT_FALSE(callback->hasFunction());
	EXPECT_TRUE(turn());
	EXPECT_EQ((std::vector<std::string> { "next" }), takeTexts());
	EXPECT_EQ(1U, countLogs("warning", "Invalid script id for 'callback'"));
}

TEST_F(EventCallbacksTest, ACallbackThatIsRegisteredByAnEventBeginsWithTheNextOne) {
	setAction([this] {
		// More than the list has room for, so its memory changes place.
		for (int i = 0; i < 20; ++i) {
			add(playerOnTurn, "write('new') return true", 10);
		}
	});
	add(playerOnTurn, "act() write('first') return true");
	add(playerOnTurn, "write('second') return true");

	EXPECT_TRUE(turn());
	EXPECT_EQ((std::vector<std::string> { "first", "second" }), takeTexts());

	setAction(nullptr);
	EXPECT_TRUE(turn());
	EXPECT_EQ(22U, takeTexts().size());
}

TEST_F(EventCallbacksTest, AnEventThatReloadsTheScriptsGoesOnWithItsCallbacks) {
	setAction([this] {
		m_events->clear();
		add(playerOnTurn, "write('new') return true");
	});
	add(playerOnTurn, "act() write('first') return true");
	add(playerOnTurn, "write('second') return true");

	EXPECT_TRUE(turn());
	EXPECT_EQ((std::vector<std::string> { "first", "second" }), takeTexts());
	EXPECT_TRUE(turn());
	EXPECT_EQ((std::vector<std::string> { "new" }), takeTexts());
}

// The answers

TEST_F(EventCallbacksTest, TheFirstRefusalStopsTheNextCallbacks) {
	for (const std::string refusal : { "return false", "return nil", "", "error('broken')" }) {
		m_events->clear();
		add(playerOnTurn, "write('first') return true");
		add(playerOnTurn, "write('second') " + refusal);
		add(playerOnTurn, "write('third') return true");
		EXPECT_FALSE(turn()) << refusal;
		EXPECT_EQ((std::vector<std::string> { "first", "second" }), takeTexts()) << refusal;
	}
	EXPECT_EQ(1U, countLogs("error", "broken"));
}

TEST_F(EventCallbacksTest, AnEventThatOnlyTellsRunsAllTheCallbacks) {
	add(playerOnWalk, "write('first') return false");
	add(playerOnWalk, "write('second') error('broken')");
	add(playerOnWalk, "write('third')");
	m_events->executeCallback(playerOnWalk, m_player, DIRECTION_NORTH);
	EXPECT_EQ((std::vector<std::string> { "first", "second", "third" }), takeTexts());
}

TEST_F(EventCallbacksTest, AReasonIsANumberOrABoolean) {
	EXPECT_EQ(RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER, targetCombat(fmt::format("return {}", static_cast<int>(RETURNVALUE_YOUMAYNOTATTACKTHISPLAYER))));
	EXPECT_EQ(RETURNVALUE_NOERROR, targetCombat("return 0"));
	EXPECT_EQ(RETURNVALUE_NOERROR, targetCombat("return true"));
	for (const std::string refusal : { "return false", "return", "return -1", "return 0 / 0", "error('broken')" }) {
		EXPECT_EQ(RETURNVALUE_NOTPOSSIBLE, targetCombat(refusal)) << refusal;
	}
}

TEST_F(EventCallbacksTest, TheFirstReasonStopsTheNextCallbacks) {
	add(creatureOnTargetCombat, "return 0", 2);
	add(creatureOnTargetCombat, fmt::format("return {}", static_cast<int>(RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE)), 1);
	add(creatureOnTargetCombat, "write('last') return 0");
	EXPECT_EQ(RETURNVALUE_YOUMAYNOTATTACKTHISCREATURE, m_events->dispatchReturnValue(creatureOnTargetCombat, m_creature, m_creature));
	EXPECT_TRUE(takeTexts().empty());
}

// The numbers

TEST_F(EventCallbacksTest, ANumberReplacesTheArgument) {
	EXPECT_EQ(50U, loseExperience("local player, exp = ... return exp / 2", 100));
	EXPECT_EQ(7U, loseExperience("return 7.9", 100));
	EXPECT_EQ(5U, loseExperience("return '5'", 100));
	EXPECT_EQ(0U, loseExperience("return -1", 100));
}

TEST_F(EventCallbacksTest, WithoutANumberTheArgumentStays) {
	for (const std::string body : { "return", "return true", "return 'text'", "return {}", "return 0 / 0", "error('broken')" }) {
		EXPECT_EQ(100U, loseExperience(body, 100)) << body;
	}
}

TEST_F(EventCallbacksTest, ANumberThatDoesNotFitBecomesTheNearestOne) {
	constexpr auto highest = std::numeric_limits<uint64_t>::max();
	EXPECT_EQ(highest, loseExperience("return 1e100", 100));
	EXPECT_EQ(highest, loseExperience("return math.huge", 100));
	EXPECT_EQ(0U, loseExperience("return -math.huge", 100));
}

TEST_F(EventCallbacksTest, TheNextCallbackReceivesTheNewNumber) {
	add(playerOnLoseExperience, "local player, exp = ... return exp * 2");
	add(playerOnLoseExperience, "local player, exp = ... return exp + 1");
	uint64_t experience = 10;
	m_events->executeCallback(playerOnLoseExperience, m_player, std::ref(experience));
	EXPECT_EQ(21U, experience);
}

TEST_F(EventCallbacksTest, OnlyTheReferencesAreReplacedInOrder) {
	add(playerOnGainSkillTries, "local player, skill, tries = ... return tries * 3");
	uint64_t tries = 5;
	m_events->executeCallback(playerOnGainSkillTries, m_player, SKILL_SWORD, std::ref(tries));
	EXPECT_EQ(15U, tries);

	add(creatureOnDrainHealth, "local creature, attacker, type1, value1, type2, value2, color1, color2 = ... return type1, value1 - 5, nil, value2 - 7, color2");
	auto damage = createDamage();
	auto primaryColor = TEXTCOLOR_RED;
	auto secondaryColor = TEXTCOLOR_BLUE;
	m_events->executeCallback(creatureOnDrainHealth, m_creature, m_creature, std::ref(damage.primary.type), std::ref(damage.primary.value), std::ref(damage.secondary.type), std::ref(damage.secondary.value), std::ref(primaryColor), std::ref(secondaryColor));
	EXPECT_EQ(COMBAT_FIREDAMAGE, damage.primary.type);
	EXPECT_EQ(-105, damage.primary.value);
	EXPECT_EQ(COMBAT_ICEDAMAGE, damage.secondary.type);
	EXPECT_EQ(-17, damage.secondary.value);
	EXPECT_EQ(TEXTCOLOR_BLUE, primaryColor);
	EXPECT_EQ(TEXTCOLOR_BLUE, secondaryColor);
}

// The damage

TEST_F(EventCallbacksTest, TheScriptChangesTheFieldsOfTheDamage) {
	add(creatureOnCombat, "local _, _, damage = ... "
	                      "write(damage.primary.type, damage.primary.value, damage.secondary.type, damage.secondary.value, damage.origin, damage.critical, damage.lifeLeech) "
	                      "damage.primary.value = -250 damage.primary.type = damage.secondary.type "
	                      "damage.secondary = { value = -1 } damage.origin = 0 damage.critical = true damage.lifeLeech = 9");
	auto damage = createDamage();
	m_events->executeCallback(creatureOnCombat, m_creature, m_creature, std::ref(damage));

	EXPECT_EQ((std::vector<std::string> { fmt::format("{} -100 {} -10 {} false 3", static_cast<int>(COMBAT_FIREDAMAGE), static_cast<int>(COMBAT_ICEDAMAGE), static_cast<int>(ORIGIN_SPELL)) }), takeTexts());
	EXPECT_EQ(COMBAT_ICEDAMAGE, damage.primary.type);
	EXPECT_EQ(-250, damage.primary.value);
	EXPECT_EQ(COMBAT_ICEDAMAGE, damage.secondary.type);
	EXPECT_EQ(-1, damage.secondary.value);
	EXPECT_EQ(ORIGIN_NONE, damage.origin);
	EXPECT_TRUE(damage.critical);
	EXPECT_EQ(9, damage.lifeLeech);
}

TEST_F(EventCallbacksTest, WrongFieldsOfTheDamageChangeNothing) {
	add(creatureOnCombat, "local _, _, damage = ... damage.primary = 5 damage.secondary.value = 'text' damage.origin = nil damage.critical = 1 damage.lifeLeech = {}");
	auto damage = createDamage();
	m_events->executeCallback(creatureOnCombat, m_creature, m_creature, std::ref(damage));
	EXPECT_EQ(COMBAT_FIREDAMAGE, damage.primary.type);
	EXPECT_EQ(-100, damage.primary.value);
	EXPECT_EQ(-10, damage.secondary.value);
	EXPECT_EQ(ORIGIN_SPELL, damage.origin);
	EXPECT_FALSE(damage.critical);
	EXPECT_EQ(3, damage.lifeLeech);
}

TEST_F(EventCallbacksTest, ADamageThatChangedBeforeARefusalStaysChanged) {
	add(creatureOnCombat, "local _, _, damage = ... damage.primary.value = damage.primary.value - 1 return true");
	add(creatureOnCombat, "local _, _, damage = ... damage.primary.value = damage.primary.value - 10 error('broken')");
	add(creatureOnCombat, "local _, _, damage = ... damage.primary.value = 0 return true");
	auto damage = createDamage();
	EXPECT_FALSE(m_events->checkCallback(creatureOnCombat, m_creature, m_creature, std::ref(damage)));
	EXPECT_EQ(-111, damage.primary.value);
}

// The arguments

TEST_F(EventCallbacksTest, AnObjectThatIsMissingIsNil) {
	add(playerOnMoveItem, "write(...) return true");
	EXPECT_TRUE(m_events->checkCallback(
		playerOnMoveItem, m_player, std::shared_ptr<Item>(), std::shared_ptr<Container>(), std::shared_ptr<Tile>(), std::shared_ptr<Thing>(),
		std::shared_ptr<Cylinder>(), std::shared_ptr<Zone>(), std::shared_ptr<Party>(), std::shared_ptr<Monster>(), static_cast<const ItemType*>(nullptr), 5U
	));
	EXPECT_EQ((std::vector<std::string> { "nil nil nil nil nil nil nil nil nil nil 5" }), takeTexts());
}

TEST_F(EventCallbacksTest, ACreatureHasItsOwnClass) {
	add(playerOnMoveCreature, "write(...) return true");
	const auto rat = createMonster("Rat");
	const auto hero = createPlayer("Hero");
	EXPECT_TRUE(m_events->checkCallback(playerOnMoveCreature, hero, rat, std::shared_ptr<Creature>(rat), std::shared_ptr<Creature>(hero)));
	const auto monster = "Monster:" + rat->getName();
	EXPECT_EQ((std::vector<std::string> { fmt::format("Player:Hero {} {} Player:Hero", monster, monster) }), takeTexts());
}

TEST_F(EventCallbacksTest, AnObjectHasTheClassOfItsType) {
	auto* L = g_luaEnvironment().getLuaState();
	for (const auto* className : { "Item", "Container", "Tile", "Party" }) {
		luaL_newmetatable(L, className);
		lua_pushcfunction(L, Lua::luaGarbageCollection);
		lua_setfield(L, -2, "__gc");
		lua_pushstring(L, className);
		lua_setfield(L, -2, "className");
		lua_pushvalue(L, -1);
		lua_setfield(L, -2, "__index");
		lua_pop(L, 1);
	}

	// An item needs its type. Other tests can have loaded them.
	auto &types = Item::items.getItems();
	const auto typeCount = types.size();
	types.resize(std::max<size_t>(typeCount, 1));

	const auto item = std::make_shared<Item>(0);
	const auto container = std::make_shared<Container>(0);
	const auto tile = std::make_shared<DynamicTile>(Position(100, 200, 7));
	add(playerOnMoveItem, "local names = {} for i, object in ipairs({ ... }) do names[i] = object.className end write(unpack(names)) return true");
	EXPECT_TRUE(m_events->checkCallback(
		playerOnMoveItem, item, std::shared_ptr<Item>(container), container, std::shared_ptr<Tile>(tile), std::shared_ptr<Cylinder>(tile),
		std::shared_ptr<Cylinder>(container), std::shared_ptr<Thing>(item), std::make_shared<Party>()
	));
	EXPECT_EQ((std::vector<std::string> { "Item Container Container Tile Tile Container Item Party" }), takeTexts());
	types.resize(typeCount);
}

TEST_F(EventCallbacksTest, AValueArrivesAsItIs) {
	add(playerOnReportBug, "local player, message, position, category, id, isOpen = ... write(player, message, position.x, position.y, position.z, category, id, isOpen) return true");
	EXPECT_TRUE(m_events->checkCallback(
		playerOnReportBug, m_player, std::string("text"), Position(100, 200, 7), static_cast<uint8_t>(255), static_cast<uint16_t>(65535), false
	));
	EXPECT_EQ((std::vector<std::string> { "nil text 100 200 7 255 65535 false" }), takeTexts());
}

TEST_F(EventCallbacksTest, TheCallsHaveALimit) {
	setAction([this] {
		(void)turn();
	});
	add(playerOnTurn, "write('call') act() return true");
	EXPECT_TRUE(turn());
	EXPECT_EQ(16U, takeTexts().size());
	EXPECT_EQ(1U, countLogs("error", "[EventCallback::execute] Call stack overflow. Too many lua script calls being nested."));
}
