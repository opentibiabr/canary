/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/prey_reroll_payload.hpp"

TEST(PreyRerollPayloadTest, ClampsExpiredDeadlinesToZero) {
	EXPECT_EQ(PreyRerollPayload::remainingSeconds(999, 1000), 0U);
	EXPECT_EQ(PreyRerollPayload::remainingSeconds(1000, 1000), 0U);
	EXPECT_EQ(PreyRerollPayload::legacyRemainingMinutes(999, 1000), 0U);
	EXPECT_EQ(PreyRerollPayload::legacyRemainingMinutes(1000, 1000), 0U);
}

TEST(PreyRerollPayloadTest, ConvertsMillisecondsWithoutUnsignedUnderflow) {
	EXPECT_EQ(PreyRerollPayload::remainingSeconds(1999, 1000), 0U);
	EXPECT_EQ(PreyRerollPayload::remainingSeconds(2000, 1000), 1U);
	EXPECT_EQ(PreyRerollPayload::remainingSeconds(61000, 1000), 60U);
	EXPECT_EQ(PreyRerollPayload::legacyRemainingMinutes(61000, 1000), 1U);
}

TEST(PreyRerollPayloadTest, SaturatesWireWidths) {
	constexpr int64_t modernOverflow = (static_cast<int64_t>(std::numeric_limits<uint32_t>::max()) + 1) * 1000;
	constexpr int64_t legacyOverflow = (static_cast<int64_t>(std::numeric_limits<uint16_t>::max()) + 1) * 60 * 1000;

	EXPECT_EQ(PreyRerollPayload::remainingSeconds(modernOverflow, 0), std::numeric_limits<uint32_t>::max());
	EXPECT_EQ(PreyRerollPayload::legacyRemainingMinutes(legacyOverflow, 0), std::numeric_limits<uint16_t>::max());
}
