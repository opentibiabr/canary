/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/light_effect.hpp"

#include "creatures/conditions/condition_support.hpp"
#include "creatures/creature.hpp"
#include "game/game.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
#endif

namespace conditions {
	namespace {
		void show(const EffectContext &context, const LightInfo &light) {
			context.creature()->setCreatureLight(light);
			g_game().changeLight(context.creature());
		}
	}

	void LightEffect::create(int32_t number) {
		const auto bits = static_cast<uint32_t>(number);
		level = static_cast<uint8_t>(bits & 0xFF);
		color = static_cast<uint8_t>((bits >> 8) & 0xFF);
	}

	bool LightEffect::setParameter(const EffectContext &, int32_t parameter, int32_t value) {
		const auto lowBits = static_cast<uint8_t>(static_cast<uint32_t>(value) & 0xFF);
		switch (parameter) {
			case CONDITION_PARAM_LIGHT_LEVEL:
				level = std::max<uint8_t>(lowBits, 1);
				return true;
			case CONDITION_PARAM_LIGHT_COLOR:
				color = lowBits;
				return true;
			default:
				return false;
		}
	}

	bool LightEffect::start(const EffectContext &context) {
		sinceLastChange = 0;
		interval = static_cast<uint32_t>(context.duration() / std::max<int32_t>(level, 1));
		show(context, LightInfo(level, color));
		return true;
	}

	Clock LightEffect::tick(const EffectContext &context, uint32_t elapsed) {
		if (elapsed == 0 || context.isPermanent()) {
			return Clock::Runs;
		}
		sinceLastChange = saturate<uint32_t>(int64_t { sinceLastChange } + elapsed);
		if (sinceLastChange >= interval) {
			sinceLastChange = 0;
			if (const LightInfo light = context.creature()->getCreatureLight(); light.level > 0) {
				show(context, LightInfo(light.level - 1, light.color));
			}
		}
		return Clock::Runs;
	}

	void LightEffect::end(const EffectContext &context) {
		context.creature()->setNormalCreatureLight();
		g_game().changeLight(context.creature());
	}

	void LightEffect::renew(const EffectContext &context, const Condition &, const LightEffect &from) {
		level = from.level;
		color = from.color;
		start(context);
	}
} // namespace conditions
