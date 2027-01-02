/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "script_events_test_fixture.hpp"

#include "creatures/players/grouping/groups.hpp"
#include "creatures/players/vocations/vocation.hpp"
#include "creatures/players/vocations/vocation_data.hpp"
#include "items/item.hpp"
#include "items/tile.hpp"
#include "lua/creature/movement.hpp"
#include "lua/functions/events/move_event_functions.hpp"

// Steps on tiles, moves items and wears them, with movement events that are real functions of scripts. A script writes an item as its id.
class MoveEventScriptsTest : public ScriptEventsTest {
protected:
	static constexpr uint16_t switchId = 1;
	static constexpr uint16_t trapId = 2;
	static constexpr uint16_t ringId = 3;
	static constexpr uint16_t teleportId = 4;
	static constexpr uint16_t lastId = teleportId;
	static constexpr uint16_t uniqueId = 1001;
	static constexpr uint16_t actionId = 2001;

	static inline const Position place { 100, 200, 7 };
	static inline const Position before { 99, 200, 7 };

	using Texts = std::vector<std::string>;

	void SetUp() override {
		ScriptEventsTest::SetUp();
		auto* L = g_luaEnvironment().getLuaState();
		MoveEventFunctions::init(L);
		luaL_newmetatable(L, "Item");
		lua_pushcfunction(L, Lua::luaGarbageCollection);
		lua_setfield(L, -2, "__gc");
		lua_pushcfunction(L, luaItemId);
		lua_setfield(L, -2, "__index");
		lua_pop(L, 1);

		// Other tests can have loaded the types, so these ones take their place only for a while.
		std::vector<ItemType> types(lastId + 1);
		for (uint16_t id = 0; id <= lastId; ++id) {
			types[id].id = id;
		}
		types[switchId].name = "switch";
		types[trapId].name = "trap";
		types[ringId].name = "ring";
		types[teleportId].name = "teleport";
		types[teleportId].type = ITEM_TYPE_TELEPORT;
		m_otherTypes = std::exchange(Item::items.getItems(), std::move(types));

		clearEvents();
		g_vocations().replaceAll({ { 1, VocationData {} } });
		m_player = createPlayer("Hero");
		m_player->setGroup(std::make_shared<Group>());
		ASSERT_TRUE(m_player->setVocation(1));
		m_player->setLastPosition(before);
		m_tile = std::make_shared<DynamicTile>(place);
	}

	void TearDown() override {
		clearEvents();
		setAction(nullptr);
		m_player.reset();
		m_tile.reset();
		Item::items.getItems() = std::move(m_otherTypes);
		ScriptEventsTest::TearDown();
	}

	static void clearEvents() {
		g_moveEvents().clearScripts();
		g_moveEvents().clearItemsXml();
	}

	/// Registers an event with a script and returns the answer. The script can still use it, in the global "event".
	std::string tryToRegister(const std::string &type, const std::string &keys, const std::string &body) const {
		return run(fmt::format("event = MoveEvent() event:type('{}') {} event:onStepIn(function(...) {} end) return tostring(event:register())", type, keys, body));
	}
	void registerEvent(const std::string &type, const std::string &keys, const std::string &body) const {
		EXPECT_EQ("true", tryToRegister(type, keys, body)) << keys;
	}
	void registerForItem(const std::string &type, uint16_t itemId, const std::string &body) const {
		registerEvent(type, fmt::format("event:id({})", itemId), body);
	}

	/// Registers an event as items.xml does it.
	static bool registerFromXml(MoveEvent_t type, uint16_t itemId, uint32_t slot = SLOTP_WHEREEVER) {
		const auto event = std::make_shared<MoveEvent>();
		event->setFromXml(true);
		event->setEventType(type);
		event->setItemId(itemId);
		event->setSlot(slot);
		return g_moveEvents().registerLuaItemEvent(event);
	}

	/// The item that comes last is the first one of the tile.
	std::shared_ptr<Item> addToTile(uint16_t itemId) const {
		const auto item = std::make_shared<Item>(itemId);
		m_tile->internalAddThing(item);
		return item;
	}

	[[nodiscard]] uint32_t stepIn() const {
		return g_moveEvents().onCreatureMove(m_player, m_tile, MOVE_EVENT_STEP_IN);
	}
	[[nodiscard]] uint32_t stepOut() const {
		return g_moveEvents().onCreatureMove(m_player, m_tile, MOVE_EVENT_STEP_OUT);
	}
	[[nodiscard]] uint32_t moveItem(const std::shared_ptr<Item> &item, bool isAdd) const {
		return g_moveEvents().onItemMove(item, m_tile, isAdd);
	}
	[[nodiscard]] uint32_t wear(const std::shared_ptr<Item> &item, Slots_t slot = CONST_SLOT_RING) const {
		return g_moveEvents().onPlayerEquip(m_player, item, slot, false);
	}
	[[nodiscard]] uint32_t canWear(const std::shared_ptr<Item> &item, Slots_t slot = CONST_SLOT_RING) const {
		return g_moveEvents().onPlayerEquip(m_player, item, slot, true);
	}
	[[nodiscard]] uint32_t takeOff(const std::shared_ptr<Item> &item, Slots_t slot = CONST_SLOT_RING) const {
		return g_moveEvents().onPlayerDeEquip(m_player, item, slot);
	}

	[[nodiscard]] const std::shared_ptr<Player> &player() const {
		return m_player;
	}

	static std::string atPlace() {
		return fmt::format("event:position({{ x = {}, y = {}, z = {} }})", place.x, place.y, place.z);
	}

	/// Writes everything that a function receives. An item has the field "id", and a position has "x".
	static inline const std::string writeArguments = "local texts = {} "
													 "for i = 1, select('#', ...) do local value = select(i, ...) "
													 "if type(value) == 'userdata' and value.id then value = 'item' .. value.id "
													 "elseif type(value) == 'table' then value = value.x and value.x .. ',' .. value.y .. ',' .. value.z or '{' .. value.uid .. value.itemid .. value.actionid .. value.type .. '}' "
													 "else value = tostring(value) end texts[i] = value end "
													 "write(table.concat(texts, ' ')) return true";

private:
	static int luaItemId(lua_State* L) {
		lua_pushnumber(L, Lua::getUserdataShared<Item>(L, 1, "Item")->getID());
		return 1;
	}

	std::shared_ptr<Player> m_player;
	std::shared_ptr<DynamicTile> m_tile;
	std::vector<ItemType> m_otherTypes;
};

// The arguments

TEST_F(MoveEventScriptsTest, AStepReceivesTheItemAndBothPlaces) {
	const std::string body = "local creature, item, to, from = ... write(select('#', ...), creature, item.id, to.x, from.x) return true";
	registerForItem("stepin", switchId, body);
	registerForItem("stepout", switchId, body);
	addToTile(switchId);
	EXPECT_EQ(1U, stepIn());
	EXPECT_EQ(1U, stepOut());
	EXPECT_EQ((Texts(2, "4 Player:Hero 1 100 99")), takeTexts());
}

TEST_F(MoveEventScriptsTest, AStepOnAPositionReceivesATableWithZeros) {
	registerEvent("stepin", atPlace(), "local creature, item, to, from = ... write(select('#', ...), creature, item, to.x, from.x) return true");
	EXPECT_EQ(1U, stepIn());
	EXPECT_EQ(1U, stepOut());
	EXPECT_EQ((Texts { "4 Player:Hero {0000} 100 99" }), takeTexts());
}

TEST_F(MoveEventScriptsTest, AnItemMoveReceivesTheTileItemOnlyWhenTheEventIsOfTheTileItem) {
	const auto tileItem = addToTile(switchId);
	const auto item = std::make_shared<Item>(trapId);
	registerForItem("removeitem", trapId, writeArguments);
	registerForItem("additem", switchId, writeArguments);
	EXPECT_EQ(1U, moveItem(item, false));
	EXPECT_EQ((Texts { "item2 100,200,7" }), takeTexts());
	EXPECT_EQ(1U, moveItem(item, true));
	EXPECT_EQ((Texts { "item2 item1 100,200,7" }), takeTexts());

	// The item is already on the tile, so its own event also runs.
	EXPECT_EQ(1U, moveItem(tileItem, true));
	EXPECT_EQ((Texts { "item1 item1 100,200,7" }), takeTexts());
}

TEST_F(MoveEventScriptsTest, AnItemThatLeavesAPositionRunsTheEventOfThePosition) {
	registerEvent("removeitem", atPlace(), writeArguments);
	registerForItem("removeitem", trapId, "write('item') return true");
	EXPECT_EQ(1U, moveItem(std::make_shared<Item>(trapId), false));
	EXPECT_EQ((Texts { "item2 100,200,7", "item" }), takeTexts());
}

TEST_F(MoveEventScriptsTest, TheEquipmentReceivesTheSlotAndTheCheck) {
	const std::string body = "local player, item, slot, isCheck = ... write(select('#', ...), player, item.id, slot, isCheck) return true";
	registerForItem("equip", ringId, body);
	registerForItem("deequip", ringId, body);
	const auto ring = std::make_shared<Item>(ringId);
	EXPECT_EQ(1U, canWear(ring));
	EXPECT_FALSE(player()->isItemAbilityEnabled(CONST_SLOT_RING));
	EXPECT_EQ(1U, wear(ring));
	EXPECT_TRUE(player()->isItemAbilityEnabled(CONST_SLOT_RING));
	EXPECT_EQ(1U, takeOff(ring));
	EXPECT_FALSE(player()->isItemAbilityEnabled(CONST_SLOT_RING));
	EXPECT_EQ((Texts { "4 Player:Hero 3 9 true", "4 Player:Hero 3 9 false", "4 Player:Hero 3 9 false" }), takeTexts());
}

// The answers

TEST_F(MoveEventScriptsTest, AnAnswerThatIsNotTrueStopsTheItemsOfTheTile) {
	addToTile(switchId);
	addToTile(trapId);
	for (const std::string no : { "return false", "return nil", "", "error('broken')" }) {
		clearEvents();
		registerForItem("stepin", switchId, "write('second') return true");
		registerForItem("stepin", trapId, "write('first') " + no);
		EXPECT_EQ(1U, stepIn()) << no;
		EXPECT_EQ((Texts { "first" }), takeTexts()) << no;
	}
	EXPECT_EQ(1U, countLogs("error", "broken"));

	for (const std::string yes : { "return true", "return 0", "return ''" }) {
		clearEvents();
		registerForItem("stepin", switchId, "write('second') return true");
		registerForItem("stepin", trapId, "write('first') " + yes);
		EXPECT_EQ(1U, stepIn()) << yes;
		EXPECT_EQ((Texts { "first", "second" }), takeTexts()) << yes;
	}
}

TEST_F(MoveEventScriptsTest, TheAnswerOfAPositionDoesNotStopTheItems) {
	addToTile(switchId);
	registerEvent("stepin", atPlace(), "write('position') return false");
	registerForItem("stepin", switchId, "write('item') return true");
	EXPECT_EQ(0U, stepIn());
	EXPECT_EQ((Texts { "position", "item" }), takeTexts());
}

TEST_F(MoveEventScriptsTest, AnItemMoveStopsOnlyAtTheItemsOfTheTile) {
	addToTile(switchId);
	addToTile(ringId);
	const auto item = std::make_shared<Item>(trapId);
	registerForItem("additem", switchId, "write('second') return true");
	registerForItem("additem", ringId, "write('first') return false");
	EXPECT_EQ(1U, moveItem(item, true)) << "the answers of the tile items are not in the result";
	EXPECT_EQ((Texts { "first" }), takeTexts());

	registerForItem("removeitem", trapId, "return false");
	EXPECT_EQ(0U, moveItem(item, false));
}

TEST_F(MoveEventScriptsTest, AScriptThatRefusesTheItemDoesNotUndoTheEquipment) {
	registerForItem("equip", ringId, "return false");
	registerForItem("deequip", ringId, "return false");
	const auto ring = std::make_shared<Item>(ringId);
	EXPECT_EQ(0U, canWear(ring));
	EXPECT_EQ(0U, wear(ring));
	EXPECT_TRUE(player()->isItemAbilityEnabled(CONST_SLOT_RING));
	EXPECT_EQ(0U, takeOff(ring));
	EXPECT_FALSE(player()->isItemAbilityEnabled(CONST_SLOT_RING));
}

TEST_F(MoveEventScriptsTest, TheScriptDoesNotRunForAPlayerWithoutTheLevel) {
	registerEvent("equip", fmt::format("event:id({}) event:level(100)", ringId), "write('script') return true");
	EXPECT_EQ(0U, canWear(std::make_shared<Item>(ringId)));
	EXPECT_TRUE(takeTexts().empty());
	EXPECT_EQ(100U, Item::items[ringId].minReqLevel);
}

// Which event runs

TEST_F(MoveEventScriptsTest, TheUniqueIdComesBeforeTheActionIdAndTheItem) {
	const auto item = addToTile(switchId);
	item->setAttribute(ItemAttribute_t::UNIQUEID, uniqueId);
	item->setAttribute(ItemAttribute_t::ACTIONID, actionId);
	registerForItem("stepin", switchId, "write('id') return true");
	(void)stepIn();
	registerEvent("stepin", fmt::format("event:aid({})", actionId), "write('aid') return true");
	(void)stepIn();
	// An event of another kind does not hide the next keys.
	registerEvent("stepout", fmt::format("event:uid({})", uniqueId), "return true");
	(void)stepIn();
	registerEvent("stepin", fmt::format("event:uid({})", uniqueId), "write('uid') return true");
	(void)stepIn();
	EXPECT_EQ((Texts { "id", "aid", "aid", "uid" }), takeTexts());
}

TEST_F(MoveEventScriptsTest, TheEquipmentLooksForTheSlot) {
	const auto ring = std::make_shared<Item>(ringId);
	registerEvent("equip", fmt::format("event:id({}) event:slot('hand')", ringId), "write('hand') return true");
	registerEvent("equip", fmt::format("event:id({}) event:slot('ring')", ringId), "write('ring') return true");
	registerEvent("equip", fmt::format("event:uid({})", uniqueId), "write('uid') return true");
	registerEvent("equip", fmt::format("event:aid({}) event:slot('left-hand')", actionId), "write('aid') return true");
	ring->setAttribute(ItemAttribute_t::UNIQUEID, uniqueId);
	ring->setAttribute(ItemAttribute_t::ACTIONID, actionId);
	for (const auto slot : { CONST_SLOT_RING, CONST_SLOT_RIGHT, CONST_SLOT_LEFT, CONST_SLOT_HEAD, CONST_SLOT_STORE_INBOX, CONST_SLOT_WHEREEVER }) {
		EXPECT_EQ(1U, canWear(ring, slot));
	}
	EXPECT_EQ((Texts { "ring", "hand", "aid" }), takeTexts());
}

TEST_F(MoveEventScriptsTest, TheEventOfItemsXmlRunsBeforeTheOneOfTheScript) {
	const auto ring = std::make_shared<Item>(ringId);
	registerForItem("equip", ringId, "write('script') return true");
	EXPECT_EQ(1U, canWear(ring));
	EXPECT_EQ(1U, takeTexts().size());

	EXPECT_TRUE(registerFromXml(MOVE_EVENT_EQUIP, ringId, SLOTP_RING));
	EXPECT_EQ(1U, canWear(ring));
	EXPECT_TRUE(takeTexts().empty());

	// The items are read again.
	g_moveEvents().clearItemsXml();
	EXPECT_EQ(1U, canWear(ring));
	EXPECT_EQ(1U, takeTexts().size());
	EXPECT_TRUE(registerFromXml(MOVE_EVENT_EQUIP, ringId, SLOTP_RING));
	EXPECT_EQ(1U, canWear(ring));
	EXPECT_TRUE(takeTexts().empty());
}

// The registration

TEST_F(MoveEventScriptsTest, OnlyTheFirstGroupOfKeysThatIsFreeRegisters) {
	const auto keys = fmt::format("event:id({}) event:uid({}) event:aid({}) ", switchId, uniqueId, actionId) + atPlace();
	auto &events = g_moveEvents();
	const auto registered = [&events] {
		const auto item = std::make_shared<Item>(trapId);
		item->setAttribute(ItemAttribute_t::ACTIONID, actionId);
		return std::array { events.hasItemId(switchId), events.hasUniqueId(uniqueId), events.getEvent(item, MOVE_EVENT_STEP_IN) != nullptr, events.hasPosition(place) };
	};
	registerEvent("stepin", keys, "return true");
	EXPECT_EQ((std::array { true, false, false, false }), registered());
	registerEvent("stepin", keys, "return true");
	EXPECT_EQ((std::array { true, true, false, false }), registered());
	registerEvent("stepin", keys, "return true");
	EXPECT_EQ((std::array { true, true, true, false }), registered());
	registerEvent("stepin", keys, "return true");
	EXPECT_EQ((std::array { true, true, true, true }), registered());
	EXPECT_EQ(0U, countLogs("warning", "missing id, aid, uid or position"));

	EXPECT_EQ("false", tryToRegister("stepin", keys, "return true"));
	EXPECT_EQ(1U, countLogs("warning", "registerLuaEvent] missing id, aid, uid or position for script: "));
}

TEST_F(MoveEventScriptsTest, AKeyThatIsTakenIsAWarning) {
	registerForItem("stepin", switchId, "write('old') return true");
	registerEvent("stepin", fmt::format("event:id({}, {})", switchId, trapId), "write('new') return true");
	EXPECT_EQ(1U, countLogs("warning", "registerEvent] duplicate move event found: 1, for script: "));
	addToTile(switchId);
	addToTile(trapId);
	EXPECT_EQ(1U, stepIn());
	EXPECT_EQ((Texts { "new", "old" }), takeTexts());

	registerEvent("stepin", atPlace(), "return true");
	EXPECT_EQ("false", tryToRegister("stepin", atPlace(), "return true"));
	EXPECT_EQ(1U, countLogs("warning", "registerEvent] duplicate move event found: ( 100, 200, 7 ), for script "));
	registerEvent("stepout", atPlace(), "return true");
}

TEST_F(MoveEventScriptsTest, AnEventWithoutATypeIsRefused) {
	EXPECT_EQ("false", run("event = MoveEvent() event:id(1) return tostring(event:register())"));
	EXPECT_EQ("false", run("event:onStepIn(function() return true end) return tostring(event:register())"));
	EXPECT_EQ(2U, countLogs("warning", "missing type for script: "));
	EXPECT_FALSE(g_moveEvents().hasItemId(switchId));
}

TEST_F(MoveEventScriptsTest, AnEventWithoutItsFunctionIsRefused) {
	EXPECT_EQ("false", run(fmt::format("event = MoveEvent() event:type('equip') event:id({}) return tostring(event:onEquip(nil))", ringId)));
	EXPECT_EQ(1U, countLogs("error", "[MoveEvent::bindFunction] Failed to load event. Script name: "));
	EXPECT_EQ("false", run("return tostring(event:register())"));
	EXPECT_EQ(1U, countLogs("warning", "missing function for script: "));
	EXPECT_FALSE(g_moveEvents().hasItemId(ringId));

	EXPECT_EQ("true true", run("return tostring(event:onEquip(function() return true end)) .. ' ' .. tostring(event:register())"));
}

TEST_F(MoveEventScriptsTest, AnEventThatLosesItsFunctionRefusesTheItem) {
	registerForItem("equip", ringId, "return true");
	EXPECT_EQ("false", run("return tostring(event:onEquip(nil))"));
	const auto ring = std::make_shared<Item>(ringId);
	EXPECT_EQ(0U, wear(ring));
	EXPECT_TRUE(player()->isItemAbilityEnabled(CONST_SLOT_RING));
	EXPECT_EQ(1U, countLogs("error", "attempt to call a nil value"));
}

TEST_F(MoveEventScriptsTest, AChangeAfterTheRegistrationCounts) {
	registerForItem("equip", ringId, "write('old') return true");
	EXPECT_EQ("true true", run("return tostring(event:slot('hand')) .. ' ' .. tostring(event:onEquip(function() write('new') return true end))"));
	const auto ring = std::make_shared<Item>(ringId);
	EXPECT_EQ(1U, canWear(ring, CONST_SLOT_RING));
	EXPECT_EQ(1U, canWear(ring, CONST_SLOT_LEFT));
	EXPECT_EQ((Texts { "new" }), takeTexts());
}

// Without a script

TEST_F(MoveEventScriptsTest, AnEventWithoutAScriptUsesOnlyItsItems) {
	EXPECT_EQ("true", run(fmt::format("event = MoveEvent() event:type('equip') event:slot('ring') event:id({}) return tostring(event:register())", ringId)));
	const auto ring = std::make_shared<Item>(ringId);
	EXPECT_EQ(1U, wear(ring));
	EXPECT_TRUE(player()->isItemAbilityEnabled(CONST_SLOT_RING));

	EXPECT_EQ("false", run(fmt::format("event = MoveEvent() event:type('stepin') event:aid({}) return tostring(event:register())", actionId)));
	EXPECT_EQ(0U, countLogs("warning", "script"));
}

TEST_F(MoveEventScriptsTest, AnItemThatIsNotAFieldDoesNotStopTheStep) {
	addToTile(switchId);
	addToTile(trapId);
	EXPECT_TRUE(registerFromXml(MOVE_EVENT_STEP_IN, trapId));
	registerForItem("stepin", switchId, "write('next') return true");
	EXPECT_EQ(0U, stepIn()) << "the answer of the native function is an error code, and its bits are not the ones of 1";
	EXPECT_EQ((Texts { "next" }), takeTexts());
}

TEST_F(MoveEventScriptsTest, AKindWithoutANativeFunctionWritesAnError) {
	EXPECT_TRUE(registerFromXml(MOVE_EVENT_ADD_ITEM, trapId));
	EXPECT_EQ(0U, moveItem(std::make_shared<Item>(trapId), true));
	EXPECT_EQ(1U, countLogs("error", "[MoveEvent::fireAddRemItem - Item trap item on position: ( 100, 200, 7 )] Move function is nullptr."));
}

// The calls

TEST_F(MoveEventScriptsTest, APlayerWhoIsAlreadyOnTheTeleportDoesNotRunItsScript) {
	registerForItem("stepin", teleportId, "write('teleport') return true");
	addToTile(teleportId);
	EXPECT_EQ(1U, stepIn());
	EXPECT_EQ((Texts { "teleport" }), takeTexts());

	player()->setLastPosition(place);
	EXPECT_EQ(1U, stepIn());
	EXPECT_TRUE(takeTexts().empty());
	EXPECT_EQ(1U, countLogs("warning", "executeStep] cannot teleport player: Hero, to the same position: ( 100, 200, 7 ) of fromPosition: ( 100, 200, 7 )"));
}

TEST_F(MoveEventScriptsTest, TheCallsHaveALimit) {
	const auto tileItem = addToTile(switchId);
	const auto item = std::make_shared<Item>(trapId);
	const auto ring = std::make_shared<Item>(ringId);
	const std::string body = "write('call') act() return true";
	registerForItem("stepin", switchId, body);
	registerEvent("stepout", atPlace(), body);
	registerForItem("equip", ringId, body);
	registerForItem("removeitem", trapId, body);
	registerForItem("additem", switchId, body);

	for (const auto &[call, message] : std::vector<std::pair<std::function<uint32_t()>, std::string>> {
			 { [this] { return stepIn(); }, "[MoveEvent::executeStep - Creature Hero item switch, position ( 100, 200, 7 )]" },
			 { [this] { return stepOut(); }, "[MoveEvent::executeStep - Creature Hero, position ( 100, 200, 7 )]" },
			 { [this, &ring] { return canWear(ring); }, "[MoveEvent::executeEquip - Player Hero item ring]" },
			 { [this, &item] { return moveItem(item, true); }, "[MoveEvent::executeAddRemItem - Item trap item on tile x: 100 y: 200 z: 7]" },
			 { [this, &item] { return moveItem(item, false); }, "[MoveEvent::executeAddRemItem - Item trap item on position: ( 100, 200, 7 )]" },
		 }) {
		setAction([&call] {
			(void)call();
		});
		EXPECT_EQ(1U, call()) << message;
		EXPECT_EQ(16U, takeTexts().size()) << message;
		EXPECT_EQ(1U, countLogs("error", message + " Call stack overflow. Too many lua script calls being nested.")) << message;
	}
}

TEST_F(MoveEventScriptsTest, AnEventThatReloadsTheScriptsGoesOnToItsEnd) {
	addToTile(switchId);
	addToTile(trapId);
	const auto ring = std::make_shared<Item>(ringId);
	setAction([] {
		g_moveEvents().clearScripts();
	});
	const std::string body = "act() write('end') return true";
	const auto registerAll = [&] {
		registerForItem("equip", ringId, body);
		registerForItem("stepin", switchId, body);
		registerForItem("stepin", trapId, body);
		// Nothing else keeps the events, as after the end of their script.
		run("event = nil collectgarbage() collectgarbage()");
	};

	registerAll();
	EXPECT_EQ(1U, stepIn());
	EXPECT_EQ((Texts { "end" }), takeTexts()) << "the event of the next item does not exist anymore";

	registerAll();
	EXPECT_EQ(1U, wear(ring));
	EXPECT_EQ((Texts { "end" }), takeTexts());
	EXPECT_EQ(1U, wear(ring));
	EXPECT_TRUE(takeTexts().empty());
}
