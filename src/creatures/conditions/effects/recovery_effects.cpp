/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/effects/recovery_effects.hpp"

#include "config/configmanager.hpp"
#include "creatures/conditions/condition_support.hpp"
#include "creatures/players/player.hpp"
#include "kv/kv.hpp"
#include "map/spectators.hpp"
#include "server/network/protocol/protocolgame.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
	#include <optional>
	#include <string>
	#include <utility>
	#include <fmt/format.h>
#endif

namespace conditions {
	namespace {
		// Buffs of players follow the spell cooldown rate of the server.
		uint32_t scaledInterval(uint32_t interval, float rate) {
			if (!(rate > 0.f)) {
				return interval;
			}
			return static_cast<uint32_t>(std::min(static_cast<double>(static_cast<float>(interval) / rate), static_cast<double>(std::numeric_limits<uint32_t>::max())));
		}

		// How many times an amount is gained in a protection zone: none, once or twice, by the daily reward streak.
		uint32_t gainsInProtectionZone(const std::shared_ptr<Player> &player, double streakToGain, double streakToDouble) {
			if (!player) {
				return 0;
			}
			const auto streak = player->kv()->scoped("daily-reward")->get("streak");
			const double days = streak ? streak->getNumber() : 0;
			if (days >= streakToDouble) {
				return 2;
			}
			return days >= streakToGain ? 1 : 0;
		}

		TextMessage healingMessage(MessageClasses type, std::string text, const Position &position, int32_t gained) {
			TextMessage message(type, std::move(text));
			message.position = position;
			message.primary = { gained, TEXTCOLOR_PASTELRED };
			return message;
		}

		void announceHealing(const std::shared_ptr<Player> &player, int32_t gained) {
			const Position &position = player->getPosition();
			const std::string healed = fmt::format("healed for {} {}.", gained, gained == 1 ? "hitpoint" : "hitpoints");
			player->sendTextMessage(healingMessage(MESSAGE_HEALED, "You were " + healed, position, gained));

			// Most of the time nobody is near, so the other text is made only for the first one who reads it.
			std::optional<TextMessage> forOthers;
			for (const auto &spectator : Spectators().find<Player>(position)) {
				const auto other = spectator->getPlayer();
				if (!other || other == player) {
					continue;
				}
				if (!forOthers) {
					forOthers = healingMessage(MESSAGE_HEALED_OTHERS, player->getName() + " was " + healed, position, gained);
				}
				other->sendTextMessage(*forOthers);
			}
		}

		void sendStats(const EffectContext &context) {
			if (const auto player = context.player()) {
				player->sendStats();
			}
		}
	}

	void Gain::wait(uint32_t elapsed) {
		waited = saturate<uint32_t>(static_cast<int64_t>(waited) + elapsed);
	}

	bool RegenerationEffect::setParameter(const EffectContext &, int32_t parameter, int32_t value) {
		switch (parameter) {
			case CONDITION_PARAM_HEALTHGAIN:
				m_health.amount = static_cast<uint32_t>(value);
				return true;
			case CONDITION_PARAM_HEALTHTICKS:
				m_health.interval = static_cast<uint32_t>(value);
				return true;
			case CONDITION_PARAM_MANAGAIN:
				m_mana.amount = static_cast<uint32_t>(value);
				return true;
			case CONDITION_PARAM_MANATICKS:
				m_mana.interval = static_cast<uint32_t>(value);
				return true;
			default:
				return false;
		}
	}

	bool RegenerationEffect::start(const EffectContext &context) {
		sendStats(context);
		return true;
	}

	Clock RegenerationEffect::tick(const EffectContext &context, uint32_t elapsed) {
		m_health.wait(elapsed);
		m_mana.wait(elapsed);

		const auto &creature = context.creature();
		const auto player = context.player();
		const bool isPlayerBuff = context.isBuff() && player;
		const float rate = isPlayerBuff ? g_configManager().getFloat(RATE_SPELL_COOLDOWN) : 1.f;
		const bool isProtected = creature->getZoneType() == ZONE_PROTECTION;

		// Returns nothing while the time has not come. When something can be gained, the count returns to 0. A negative
		// amount is a loss, and a gain of 0 still counts because it updates the stats of the player.
		const auto collect = [&](Gain &gain, double streakToGain, double streakToDouble) -> std::optional<int32_t> {
			if (gain.waited < scaledInterval(gain.interval, rate)) {
				return std::nullopt;
			}
			const uint32_t times = isProtected ? gainsInProtectionZone(player, streakToGain, streakToDouble) : 1;
			if (times == 0) {
				return std::nullopt;
			}
			gain.waited = 0;
			// Doubling a very large gain must not turn it into a loss.
			return saturate<int32_t>(int64_t { static_cast<int32_t>(gain.amount) } * times);
		};

		if (const auto gained = collect(m_health, 2, 5)) {
			const int64_t before = creature->getHealth();
			creature->changeHealth(*gained);
			const int64_t difference = creature->getHealth() - before;
			if (isPlayerBuff && difference > 0) {
				announceHealing(player, saturate<int32_t>(difference));
			}
		}
		if (!context.running()) {
			return Clock::Runs;
		}
		if (const auto gained = collect(m_mana, 3, 6)) {
			creature->changeMana(*gained);
		}
		return Clock::Runs;
	}

	void RegenerationEffect::end(const EffectContext &context) {
		sendStats(context);
	}

	void RegenerationEffect::renew(const EffectContext &, const Condition &, const RegenerationEffect &from) {
		m_health.take(from.m_health);
		m_mana.take(from.m_mana);
	}

	void RegenerationEffect::refreshed(const EffectContext &context) {
		sendStats(context);
	}

	bool SoulEffect::setParameter(const EffectContext &, int32_t parameter, int32_t value) {
		switch (parameter) {
			case CONDITION_PARAM_SOULGAIN:
				m_soul.amount = static_cast<uint32_t>(value);
				return true;
			case CONDITION_PARAM_SOULTICKS:
				m_soul.interval = static_cast<uint32_t>(value);
				return true;
			default:
				return false;
		}
	}

	Clock SoulEffect::tick(const EffectContext &context, uint32_t elapsed) {
		m_soul.wait(elapsed);
		if (m_soul.waited < m_soul.interval) {
			return Clock::Runs;
		}
		// Only players have soul.
		const auto player = context.player();
		if (!player || player->getZoneType() == ZONE_PROTECTION) {
			return Clock::Runs;
		}
		m_soul.waited = 0;
		player->changeSoul(static_cast<int32_t>(m_soul.amount));
		return Clock::Runs;
	}

	void SoulEffect::renew(const EffectContext &, const Condition &, const SoulEffect &from) {
		m_soul.take(from.m_soul);
	}
} // namespace conditions
