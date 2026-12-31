/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "creatures/combat/spells.hpp"
#include "creatures/players/grouping/groups.hpp"
#include "items/containers/container.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lua/creature/actions.hpp"
#include "lua/functions/events/action_functions.hpp"

// Uses items whose actions are real functions of scripts. The player has no client, so the tests see what a use does, but not its messages.
class ActionScriptsTest : public ScriptEventsTest {
protected:
	static constexpr uint16_t leverId = 1;
	static constexpr uint16_t backpackId = 2;
	static constexpr uint16_t runeId = 3;
	static constexpr uint16_t uniqueId = 1001;
	static constexpr uint16_t actionId = 2001;

	// A position with this x is not in the map, so every reach accepts it. The first one is the first place of the open container 0.
	static inline const Position inBackpack { 0xFFFF, 0x40, 0 };
	static inline const Position inInventory { 0xFFFF, 5, 0 };
	static inline const Position nowhere { 0xFFFF, 0, 0 };
	static inline const Position onTheFloor { 100, 200, 7 };

	void SetUp() override {
		ScriptEventsTest::SetUp();
		auto* L = g_luaEnvironment().getLuaState();
		ActionFunctions::init(L);
		for (const auto* className : { "Item", "Container" }) {
			luaL_newmetatable(L, className);
			lua_pushcfunction(L, Lua::luaGarbageCollection);
			lua_setfield(L, -2, "__gc");
			lua_pushstring(L, className);
			lua_setfield(L, -2, "className");
			lua_pushvalue(L, -1);
			lua_setfield(L, -2, "__index");
			lua_pop(L, 1);
		}

		// Other tests can have loaded the types, so these ones take their place only for a while.
		std::vector<ItemType> types(runeId + 1);
		for (uint16_t id = 0; id <= runeId; ++id) {
			types[id].id = id;
		}
		types[leverId].name = "lever";
		types[backpackId].name = "backpack";
		types[backpackId].maxItems = 20;
		types[runeId].name = "rune";
		m_otherTypes = std::exchange(Item::items.getItems(), std::move(types));

		g_actions().clear();
		g_spells().clear();
		m_player = createPlayer("Hero");
		m_player->setGroup(std::make_shared<Group>());
		m_tile = std::make_shared<DynamicTile>(onTheFloor);
	}

	void TearDown() override {
		g_actions().clear();
		g_spells().clear();
		setAction(nullptr);
		m_player.reset();
		m_tile.reset();
		Item::items.getItems() = std::move(m_otherTypes);
		ScriptEventsTest::TearDown();
	}

	/// Registers an action with a script. The script can still use it, in the global "action".
	void registerAction(const std::string &keys, const std::string &body) const {
		EXPECT_EQ("true", run("action = Action() " + keys + " action:onUse(function(...) " + body + " end) return tostring(action:register())"));
	}
	void registerLever(const std::string &body) const {
		registerAction(fmt::format("action:id({})", leverId), body);
	}

	/// An item on the floor. Without a place the server counts it as removed.
	template <typename T = Item>
	[[nodiscard]] std::shared_ptr<T> createItem(uint16_t id) const {
		const auto item = std::make_shared<T>(id);
		item->setParent(m_tile);
		return item;
	}

	[[nodiscard]] bool use(const std::shared_ptr<Item> &item, bool isHotkey = false) const {
		return g_actions().useItem(m_player, inInventory, 0, item, isHotkey);
	}
	[[nodiscard]] bool useWith(const std::shared_ptr<Item> &item, const Position &target, const std::shared_ptr<Creature> &creature = nullptr, bool isHotkey = false) const {
		return g_actions().useItemEx(m_player, inInventory, target, 0, item, isHotkey, creature);
	}

	[[nodiscard]] const std::shared_ptr<Player> &player() const {
		return m_player;
	}
	[[nodiscard]] const std::shared_ptr<DynamicTile> &tile() const {
		return m_tile;
	}

private:
	std::shared_ptr<Player> m_player;
	std::shared_ptr<DynamicTile> m_tile;
	std::vector<ItemType> m_otherTypes;
};

namespace {
	/// Writes everything that the function receives. The target is given as a Lua expression, and so is its class.
	std::string writeArguments(std::string_view target) {
		return fmt::format("local player, item, from, target, to, isHotkey = ... "
		                   "local function at(position) return table.concat({{ position.x, position.y, position.z }}, ',') end "
		                   "write(select('#', ...), player, item.className, at(from), {}, at(to), isHotkey) return true",
		                   target);
	}
}

// The arguments

TEST_F(ActionScriptsTest, AUseHasNoTarget) {
	registerLever(writeArguments("target, target.itemid"));
	EXPECT_TRUE(use(createItem(leverId)));
	EXPECT_TRUE(use(createItem(leverId), true));
	EXPECT_EQ((std::vector<std::string> { "6 Player:Hero Item 65535,5,0 {0000} 0 65535,5,0 false", "6 Player:Hero Item 65535,5,0 {0000} 0 65535,5,0 true" }), takeTexts());
}

TEST_F(ActionScriptsTest, AUseWithNothingReceivesATableWithZeros) {
	registerLever(writeArguments("target, target.itemid"));
	EXPECT_TRUE(useWith(createItem(leverId), nowhere));
	EXPECT_EQ((std::vector<std::string> { "6 Player:Hero Item 65535,5,0 {0000} 0 65535,0,0 false" }), takeTexts());
	EXPECT_EQ(0U, countLogs("error", "Lua Script Error"));
}

TEST_F(ActionScriptsTest, AUseWithAnItemReceivesTheItem) {
	const auto backpack = createItem<Container>(backpackId);
	backpack->addItem(std::make_shared<Item>(leverId));
	backpack->addItem(std::make_shared<Container>(backpackId));
	player()->addContainer(0, backpack);

	registerLever(writeArguments("target.className"));
	EXPECT_TRUE(useWith(createItem(leverId), inBackpack));
	EXPECT_TRUE(useWith(createItem(leverId), Position(inBackpack.x, inBackpack.y, 1), nullptr, true));
	EXPECT_EQ((std::vector<std::string> { "6 Player:Hero Item 65535,5,0 Item 65535,64,0 false", "6 Player:Hero Item 65535,5,0 Container 65535,64,1 true" }), takeTexts());
}

TEST_F(ActionScriptsTest, AUseWithACreatureReceivesTheCreature) {
	registerLever(writeArguments("target"));
	const auto rat = createMonster("Rat");
	EXPECT_TRUE(useWith(createItem(leverId), nowhere, rat));
	EXPECT_TRUE(useWith(createItem(leverId), nowhere, player(), true));
	EXPECT_EQ((std::vector<std::string> { fmt::format("6 Player:Hero Item 65535,5,0 Monster:{} 65535,0,0 false", rat->getName()), "6 Player:Hero Item 65535,5,0 Player:Hero 65535,0,0 true" }), takeTexts());
}

// The answers

TEST_F(ActionScriptsTest, TheScriptAnswersTheUse) {
	const auto lever = createItem(leverId);
	const auto rat = createMonster("Rat");
	for (const std::string yes : { "return true", "return 0", "return ''" }) {
		g_actions().clear();
		registerLever("write('call') " + yes);
		EXPECT_TRUE(use(lever)) << yes;
		EXPECT_TRUE(useWith(lever, nowhere, rat)) << yes;
		EXPECT_EQ(2U, takeTexts().size()) << yes;
	}
	for (const std::string no : { "return false", "return nil", "", "error('broken')" }) {
		g_actions().clear();
		registerLever("write('call') " + no);
		EXPECT_FALSE(use(lever)) << no;
		EXPECT_FALSE(useWith(lever, nowhere, rat)) << no;
		EXPECT_EQ(2U, takeTexts().size()) << no;
	}
	EXPECT_EQ(2U, countLogs("error", "broken"));
}

TEST_F(ActionScriptsTest, AContainerOpensWhenTheScriptSaysNo) {
	const auto backpack = createItem<Container>(backpackId);
	registerAction(fmt::format("action:id({})", backpackId), "write('call') return false");
	EXPECT_TRUE(use(backpack));
	EXPECT_EQ(0, player()->getContainerID(backpack));
	EXPECT_TRUE(use(backpack));
	EXPECT_EQ(-1, player()->getContainerID(backpack)) << "the second use closes it";
	EXPECT_EQ(2U, takeTexts().size());

	// "Use with" has nothing after the script.
	EXPECT_FALSE(useWith(backpack, nowhere));
	EXPECT_EQ(-1, player()->getContainerID(backpack));
}

TEST_F(ActionScriptsTest, AContainerStaysClosedWhenTheScriptSaysYes) {
	const auto backpack = createItem<Container>(backpackId);
	registerAction(fmt::format("action:id({})", backpackId), "return true");
	EXPECT_TRUE(use(backpack));
	EXPECT_EQ(-1, player()->getContainerID(backpack));
}

TEST_F(ActionScriptsTest, AnItemThatTheScriptRemovedIsNotUsed) {
	const auto backpack = createItem<Container>(backpackId);
	setAction([&backpack] {
		backpack->resetParent();
	});
	registerAction(fmt::format("action:id({})", backpackId), "act() return false");
	EXPECT_FALSE(use(backpack));
	EXPECT_EQ(-1, player()->getContainerID(backpack));
}

// The function

TEST_F(ActionScriptsTest, AnActionThatLosesItsFunctionFailsOnlyInUseWith) {
	const auto backpack = createItem<Container>(backpackId);
	registerAction(fmt::format("action:id({})", backpackId), "write('call') return true");
	EXPECT_EQ("false", run("return tostring(action:onUse(nil))"));

	EXPECT_TRUE(use(backpack)) << "it opens like any container";
	EXPECT_EQ(0, player()->getContainerID(backpack));
	EXPECT_EQ(0U, countLogs("error", "Lua Script Error"));

	EXPECT_FALSE(useWith(backpack, nowhere));
	EXPECT_EQ(1U, countLogs("error", "attempt to call a nil value"));
	EXPECT_TRUE(takeTexts().empty());
}

TEST_F(ActionScriptsTest, OnlyAFunctionCanBeTheScript) {
	EXPECT_EQ("false", run("action = Action() action:id(1) return tostring(action:register())"));
	EXPECT_EQ(0U, getLogger().logCount());

	EXPECT_EQ("false", run("return tostring(action:onUse('text'))"));
	EXPECT_EQ(1U, countLogs("error", "[Action::bindFunction] Failed to load event. Script name: "));
	EXPECT_EQ("false", run("return tostring(action:register())"));

	EXPECT_EQ("true true", run("return tostring(action:onUse(function() write('last') return true end)) .. ' ' .. tostring(action:register())"));
	EXPECT_TRUE(use(createItem(leverId)));
	EXPECT_EQ((std::vector<std::string> { "last" }), takeTexts());
}

TEST_F(ActionScriptsTest, AFunctionGivenAfterTheRegistrationCounts) {
	registerLever("write('old') return true");
	EXPECT_EQ("true", run("return tostring(action:onUse(function() write('new') return true end))"));
	EXPECT_TRUE(use(createItem(leverId)));
	EXPECT_EQ((std::vector<std::string> { "new" }), takeTexts());
}

TEST_F(ActionScriptsTest, AUseDoesNotCastARune) {
	const auto rune = std::make_shared<RuneSpell>();
	rune->setRuneItemId(runeId);
	rune->setAggressive(false);
	rune->setSelfTarget(true);
	pushFunction("write('cast') return true");
	EXPECT_TRUE(rune->loadRuneSpellScriptId());
	lua_settop(g_luaEnvironment().getLuaState(), 0);
	EXPECT_TRUE(g_spells().registerRuneLuaEvent(rune));
	player()->setFlag(PlayerFlags_t::IgnoreSpellCheck);
	player()->setFlag(PlayerFlags_t::HasNoExhaustion);

	const auto item = createItem(runeId);
	EXPECT_FALSE(use(item));
	EXPECT_TRUE(takeTexts().empty());
	EXPECT_EQ(0U, countLogs("error", ""));

	EXPECT_TRUE(useWith(item, nowhere, player()));
	EXPECT_EQ((std::vector<std::string> { "cast" }), takeTexts());
}

// The keys

TEST_F(ActionScriptsTest, OnlyTheFirstKindOfKeyThatIsFreeRegisters) {
	const auto withId = createItem(leverId);
	const auto withUniqueId = createItem(backpackId);
	withUniqueId->setAttribute(ItemAttribute_t::UNIQUEID, uniqueId);
	const auto withActionId = createItem(backpackId);
	withActionId->setAttribute(ItemAttribute_t::ACTIONID, actionId);
	const auto withPosition = createItem(backpackId);
	const auto withAll = createItem(leverId);
	withAll->setAttribute(ItemAttribute_t::UNIQUEID, uniqueId);
	withAll->setAttribute(ItemAttribute_t::ACTIONID, actionId);

	// Each action has all the keys, and the ones before it took the first kinds.
	const auto keys = fmt::format("action:id({}) action:uid({}) action:aid({}) action:position({{ x = {}, y = {}, z = {} }})", leverId, uniqueId, actionId, onTheFloor.x, onTheFloor.y, onTheFloor.z);
	const auto useAll = [&] {
		for (const auto &item : { withId, withUniqueId, withActionId, withPosition, withAll }) {
			if (!use(item)) {
				run("write('-')");
			}
		}
		return takeTexts();
	};
	registerAction(keys, "write('id') return true");
	EXPECT_EQ((std::vector<std::string> { "id", "-", "-", "-", "id" }), useAll());
	registerAction(keys, "write('uid') return true");
	EXPECT_EQ((std::vector<std::string> { "id", "uid", "-", "-", "uid" }), useAll());
	registerAction(keys, "write('aid') return true");
	EXPECT_EQ((std::vector<std::string> { "id", "uid", "aid", "-", "uid" }), useAll());
	EXPECT_EQ(0U, countLogs("warning", "missing id/aid/uid/position"));
	// All the items are on this place.
	registerAction(keys, "write('position') return true");
	EXPECT_EQ((std::vector<std::string>(5, "position")), useAll());
}

TEST_F(ActionScriptsTest, AKeyThatIsTakenIsAWarning) {
	const auto place = [](uint16_t x) {
		return fmt::format("action:position({{ x = {}, y = 200, z = 7 }})", x);
	};
	for (const auto &[keys, warning] : std::vector<std::pair<std::string, std::string>> {
			 { "action:id(2, 1, 3)", "[registerLuaItemEvent] - Duplicate registered item with id: 1 in range from id: 2, to id: 3, for script: " },
			 { "action:uid(2) action:uid(1, 3)", "[registerLuaUniqueEvent] duplicate registered item with uid: 1 in range from uid: 2, to uid: 3, for script: " },
			 { "action:aid(2, 1, 3)", "[registerLuaActionEvent] duplicate registered item with aid: 1 in range from aid: 2, to aid: 3, for script: " },
			 { place(2) + place(1), "[registerLuaPositionEvent] duplicate registered script with range position: ( 1, 200, 7 ), for script: " },
		 }) {
		const auto kind = keys.substr(0, keys.find('('));
		const auto first = kind == "action:position" ? place(1) : kind + "(1)";
		registerAction(first, "return true");
		EXPECT_EQ(0U, countLogs("warning", warning));
		registerAction(keys, "return true");
		EXPECT_EQ(1U, countLogs("warning", warning)) << kind;
	}
	EXPECT_EQ(0U, countLogs("warning", "missing id/aid/uid/position"));
}

TEST_F(ActionScriptsTest, TheFirstActionOfAnItemStays) {
	registerLever("write('first') return true");
	// The answer of register() is true also when nothing was registered.
	registerLever("write('second') return true");
	EXPECT_EQ(1U, countLogs("warning", "[registerLuaItemEvent] - Duplicate registered item with id: 1 in range from id: 1, to id: 1, for script: "));
	EXPECT_EQ(1U, countLogs("warning", "missing id/aid/uid/position for one script event, for script: "));

	EXPECT_TRUE(use(createItem(leverId)));
	EXPECT_EQ((std::vector<std::string> { "first" }), takeTexts());
}

TEST_F(ActionScriptsTest, AKeyWithoutANumberIsZero) {
	registerAction("action:id()", "write('zero') return true");
	EXPECT_TRUE(use(createItem(0)));
	EXPECT_EQ((std::vector<std::string> { "zero" }), takeTexts());
}

TEST_F(ActionScriptsTest, AKeyNeedsAnAction) {
	// The report of an error asks the environment which script it is.
	ASSERT_TRUE(Lua::reserveScriptEnv());
	for (const std::string method : { "id", "uid", "aid", "position", "onUse", "register" }) {
		EXPECT_EQ("false", run("return tostring(Action." + method + "(nil, 1))")) << method;
	}
	Lua::resetScriptEnv();
	EXPECT_EQ(6U, countLogs("error", "Action not found"));
}

// The calls

TEST_F(ActionScriptsTest, TheCallsHaveALimit) {
	const auto lever = createItem(leverId);
	setAction([this, &lever] {
		(void)use(lever);
	});
	registerLever("write('call') act() return true");
	EXPECT_TRUE(use(lever));
	EXPECT_EQ(16U, takeTexts().size());
	EXPECT_EQ(1U, countLogs("error", "[Action::executeUse - Player Hero, on item lever] Call stack overflow. Too many lua script calls being nested."));

	setAction(nullptr);
	EXPECT_TRUE(use(lever));
	EXPECT_EQ(1U, takeTexts().size());
}

TEST_F(ActionScriptsTest, AnActionThatReloadsTheScriptsGoesOnToItsEnd) {
	const auto lever = createItem(leverId);
	setAction([] {
		g_actions().clear();
	});
	for (const bool isUseWith : { false, true }) {
		registerLever("act() write('end') return true");
		// Nothing else keeps the action, as after the end of its script.
		run("action = nil collectgarbage() collectgarbage()");
		EXPECT_TRUE(isUseWith ? useWith(lever, nowhere) : use(lever));
		EXPECT_EQ((std::vector<std::string> { "end" }), takeTexts());

		EXPECT_FALSE(isUseWith ? useWith(lever, nowhere) : use(lever));
		EXPECT_TRUE(takeTexts().empty());
	}
}
