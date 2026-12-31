/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/creature/creature_event_subscriptions.hpp"

#include "lua/creature/creatureevent.hpp"

#include <gtest/gtest.h>

namespace {
	std::shared_ptr<CreatureEvent> createEvent(const std::string &name, CreatureEventType_t type) {
		auto event = std::make_shared<CreatureEvent>();
		event->setName(name);
		CreatureEvents().changeEventType(event, type);
		event->setLoaded(true);
		return event;
	}
}

TEST(CreatureEventSubscriptionsTest, TheEventsOfAKindKeepTheirOrder) {
	const auto second = createEvent("B", CREATURE_EVENT_DEATH);
	const auto think = createEvent("Think", CREATURE_EVENT_THINK);
	const auto first = createEvent("A", CREATURE_EVENT_DEATH);

	CreatureEventSubscriptions subscriptions;
	EXPECT_TRUE(subscriptions.select(CREATURE_EVENT_DEATH).empty());
	EXPECT_TRUE(subscriptions.add(second));
	EXPECT_TRUE(subscriptions.add(think));
	EXPECT_TRUE(subscriptions.add(first));

	EXPECT_EQ((CreatureEventList { second, first }), subscriptions.select(CREATURE_EVENT_DEATH));
	EXPECT_EQ((CreatureEventList { think }), subscriptions.select(CREATURE_EVENT_THINK));
	EXPECT_TRUE(subscriptions.select(CREATURE_EVENT_KILL).empty());
}

TEST(CreatureEventSubscriptionsTest, TheSameEventIsAddedOnlyOnce) {
	const auto event = createEvent("Death", CREATURE_EVENT_DEATH);
	CreatureEventSubscriptions subscriptions;
	EXPECT_FALSE(subscriptions.add(nullptr));
	EXPECT_TRUE(subscriptions.add(event));
	EXPECT_FALSE(subscriptions.add(event));
	EXPECT_EQ(1U, subscriptions.select(CREATURE_EVENT_DEATH).size());
}

// A script can change the kind of an event that a creature already has.
TEST(CreatureEventSubscriptionsTest, AddingAgainBringsTheKindUpToDate) {
	const auto event = createEvent("Changed", CREATURE_EVENT_DEATH);
	CreatureEventSubscriptions subscriptions;
	EXPECT_TRUE(subscriptions.add(event));

	CreatureEvents().changeEventType(event, CREATURE_EVENT_THINK);
	EXPECT_TRUE(subscriptions.select(CREATURE_EVENT_THINK).empty());
	EXPECT_FALSE(subscriptions.add(event));
	EXPECT_EQ((CreatureEventList { event }), subscriptions.select(CREATURE_EVENT_THINK));
}

// Only the kind decides the answer. The scripts and the monsters that change type depend on it.
TEST(CreatureEventSubscriptionsTest, RemovingAnswersIfThereWasAnEventOfTheKind) {
	const auto event = createEvent("Death", CREATURE_EVENT_DEATH);
	const auto other = createEvent("Other", CREATURE_EVENT_DEATH);
	CreatureEventSubscriptions subscriptions;
	EXPECT_FALSE(subscriptions.remove(nullptr));
	EXPECT_FALSE(subscriptions.remove(event));

	EXPECT_TRUE(subscriptions.add(event));
	EXPECT_TRUE(subscriptions.remove(other));
	EXPECT_EQ((CreatureEventList { event }), subscriptions.select(CREATURE_EVENT_DEATH));

	EXPECT_TRUE(subscriptions.remove(event));
	EXPECT_TRUE(subscriptions.select(CREATURE_EVENT_DEATH).empty());
	EXPECT_FALSE(subscriptions.remove(event));
	EXPECT_TRUE(subscriptions.add(event));
}

// Without a new registration, an event whose kind changed does not run as the new kind.
TEST(CreatureEventSubscriptionsTest, RemovingAnotherEventDoesNotStartAChangedOne) {
	const auto changed = createEvent("Changed", CREATURE_EVENT_THINK);
	const auto other = createEvent("Other", CREATURE_EVENT_TEXTEDIT);
	CreatureEventSubscriptions subscriptions;
	EXPECT_TRUE(subscriptions.add(changed));
	EXPECT_TRUE(subscriptions.add(other));

	CreatureEvents().changeEventType(changed, CREATURE_EVENT_PREPAREDEATH);
	EXPECT_TRUE(subscriptions.remove(other));
	EXPECT_TRUE(subscriptions.select(CREATURE_EVENT_PREPAREDEATH).empty());
	EXPECT_FALSE(subscriptions.add(changed));
	EXPECT_EQ((CreatureEventList { changed }), subscriptions.select(CREATURE_EVENT_PREPAREDEATH));
}

// The list is empty and the first kind of the event is still marked.
TEST(CreatureEventSubscriptionsTest, AKindCanStayWithoutEvents) {
	const auto event = createEvent("Changed", CREATURE_EVENT_THINK);
	CreatureEventSubscriptions subscriptions;
	EXPECT_TRUE(subscriptions.add(event));
	CreatureEvents().changeEventType(event, CREATURE_EVENT_DEATH);
	EXPECT_FALSE(subscriptions.add(event));
	EXPECT_TRUE(subscriptions.remove(event));

	EXPECT_TRUE(subscriptions.select(CREATURE_EVENT_THINK).empty());
	EXPECT_TRUE(subscriptions.remove(createEvent("Think", CREATURE_EVENT_THINK)));
	EXPECT_FALSE(subscriptions.remove(createEvent("Think", CREATURE_EVENT_THINK)));
	EXPECT_TRUE(subscriptions.add(event));
}

TEST(CreatureEventSubscriptionsTest, TheSelectionIsACopy) {
	const auto event = createEvent("Death", CREATURE_EVENT_DEATH);
	CreatureEventSubscriptions subscriptions;
	EXPECT_TRUE(subscriptions.add(event));

	const auto selection = subscriptions.select(CREATURE_EVENT_DEATH);
	EXPECT_TRUE(subscriptions.remove(event));
	EXPECT_TRUE(subscriptions.add(createEvent("Other", CREATURE_EVENT_DEATH)));
	EXPECT_EQ((CreatureEventList { event }), selection);
}

// Between a reload and the new registration the event has no function, and a death that it cannot answer would be refused.
TEST(CreatureEventSubscriptionsTest, AnEventThatIsNotLoadedIsLeftOutButNotForgotten) {
	const auto event = createEvent("Death", CREATURE_EVENT_PREPAREDEATH);
	CreatureEventSubscriptions subscriptions;
	EXPECT_TRUE(subscriptions.add(event));

	event->setLoaded(false);
	EXPECT_TRUE(subscriptions.select(CREATURE_EVENT_PREPAREDEATH).empty());
	event->setLoaded(true);
	EXPECT_EQ((CreatureEventList { event }), subscriptions.select(CREATURE_EVENT_PREPAREDEATH));
}

// A script can ask for the events of any number.
TEST(CreatureEventSubscriptionsTest, ANumberThatIsNotAKindHasNoEvents) {
	CreatureEventSubscriptions subscriptions;
	for (const auto &kind : creatureEventKinds) {
		EXPECT_TRUE(subscriptions.add(createEvent(std::string(kind.word), kind.type)));
	}
	for (int number = 0; number <= 255; ++number) {
		const bool isKind = number >= CREATURE_EVENT_LOGIN && number <= CREATURE_EVENT_EXTENDED_OPCODE;
		EXPECT_EQ(isKind ? 1U : 0U, subscriptions.select(static_cast<CreatureEventType_t>(number)).size()) << number;
	}
}
