/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include <gtest/gtest.h>

#include "creatures/players/components/wheel/player_wheel.hpp"
#include "creatures/players/components/wheel/wheel_definitions.hpp"
#include "creatures/players/components/wheel/wheel_gems.hpp"
#include "creatures/players/player.hpp"
#include "enums/player_wheel.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/in_memory_logger.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <memory>
	#include <string>
#endif

class WheelGemSpellBonusTest : public ::testing::Test {
protected:
	static void SetUpTestSuite() {
		previousTestContainer = DI::getTestContainer();
		InMemoryLogger::install(injector);
		DI::setTestContainer(&injector);
	}

	static void TearDownTestSuite() {
		DI::setTestContainer(previousTestContainer);
	}

	static void expectDamage(WheelGemSupremeModifier_t modifier, Vocation_t vocation, const std::string &spellName, const std::array<int32_t, 4> &expected) {
		for (uint8_t grade = 0; grade < expected.size(); ++grade) {
			const auto player = std::make_shared<Player>();
			WheelModifierContext context(player->wheel(), vocation);
			context.addStrategies(modifier, grade);
			context.executeStrategies();
			EXPECT_EQ(expected[grade], player->wheel().getSpellBonus(spellName, WheelSpellBoost_t::DAMAGE)) << spellName << " grade " << static_cast<int>(grade);
		}
	}

private:
	inline static di::extension::injector<> injector {};
	inline static di::extension::injector<>* previousTestContainer = nullptr;
};

// The published values are 6.5, 7.2, 7.9 and 9.75 (Groundshaker: 6.5, 7.15, 7.8 and 9.75).
TEST_F(WheelGemSpellBonusTest, FractionalDamageBonusesAreRoundedForEveryGrade) {
	expectDamage(WheelGemSupremeModifier_t::Monk_FlurryOfBlows_DamageIncrease, Vocation_t::VOCATION_MONK, "Flurry of Blows", { 7, 7, 8, 10 });
	expectDamage(WheelGemSupremeModifier_t::Knight_Groundshaker_DamageIncrease, Vocation_t::VOCATION_KNIGHT, "Groundshaker", { 7, 7, 8, 10 });
}
