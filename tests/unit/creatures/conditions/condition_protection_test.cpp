/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition_protection.hpp"

#include <gtest/gtest.h>

TEST(ConditionProtectionTest, EachItemThatSuppressesCountsOnce) {
	ConditionProtection protection;
	protection.release(CONDITION_DRUNK);
	EXPECT_FALSE(protection.isSuppressed(CONDITION_DRUNK));

	protection.suppress(CONDITION_DRUNK);
	protection.suppress(CONDITION_DRUNK);
	protection.release(CONDITION_DRUNK);
	EXPECT_TRUE(protection.isSuppressed(CONDITION_DRUNK));
	EXPECT_FALSE(protection.isSuppressed(CONDITION_FIRE));

	protection.release(CONDITION_DRUNK);
	EXPECT_FALSE(protection.isSuppressed(CONDITION_DRUNK));
}

TEST(ConditionProtectionTest, OnlyTypesWithDelayRememberTheTime) {
	ConditionProtection protection;
	EXPECT_FALSE(protection.wasReceivedWithin(CONDITION_FIRE, 10000, 2000));

	protection.received(CONDITION_FIRE, 10000);
	protection.received(CONDITION_HASTE, 10000);
	EXPECT_TRUE(protection.wasReceivedWithin(CONDITION_FIRE, 11999, 2000));
	EXPECT_FALSE(protection.wasReceivedWithin(CONDITION_FIRE, 12000, 2000));
	EXPECT_FALSE(protection.wasReceivedWithin(CONDITION_FIRE, 10000, 0));
	EXPECT_FALSE(protection.wasReceivedWithin(CONDITION_HASTE, 10000, 2000));
}

TEST(ConditionProtectionTest, ProtectionIncludesItsLastMoment) {
	ConditionProtection protection;
	EXPECT_FALSE(protection.isProtected(CONDITION_FEARED, 10000));

	protection.protectUntil(CONDITION_FEARED, 20000);
	EXPECT_TRUE(protection.isProtected(CONDITION_FEARED, 20000));
	EXPECT_FALSE(protection.isProtected(CONDITION_FEARED, 20001));
	EXPECT_FALSE(protection.isProtected(CONDITION_POISON, 20000));
}
