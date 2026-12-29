/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"

#include "creatures/conditions/condition_archive.hpp"
#include "creatures/conditions/condition_rules.hpp"
#include "creatures/creature.hpp"
#include "game/game.hpp"
#include "lib/logging/logger.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
	#include <variant>
#endif

using conditions::EffectContext;

namespace {
	const std::shared_ptr<Creature> noCreature;

	// Calls the function with the effect that the condition uses.
	template <typename EffectVariant, typename Function>
	decltype(auto) withEffect(EffectVariant &effect, Function &&function) {
		return std::visit([&function](auto &alternative) -> decltype(auto) { return function(alternative); }, effect);
	}

	// The attributes that identify a condition. They are read before it exists.
	struct SavedIdentity {
		int8_t type = 0;
		int32_t id = 0;
		int32_t duration = 0;
		bool buff = false;
		uint32_t subId = 0;

		template <typename Self, typename Archive>
		static void saved(Self &self, Archive &archive) {
			archive.template value<int8_t>(CONDITIONATTR_TYPE, self.type);
			archive.template value<int32_t>(CONDITIONATTR_ID, self.id);
			archive.template value<int32_t>(CONDITIONATTR_TICKS, self.duration);
			archive.template value<uint8_t>(CONDITIONATTR_ISBUFF, self.buff);
			archive.template value<uint32_t>(CONDITIONATTR_SUBID, self.subId);
		}

		[[nodiscard]] bool isValid() const {
			return type >= 0 && id >= std::numeric_limits<int8_t>::min() && id <= std::numeric_limits<int8_t>::max() && conditions::ruleOf(static_cast<ConditionType_t>(type)).exists();
		}
	};
}

template <typename Self, typename Archive>
void Condition::saved(Self &self, Archive &archive) {
	archive.template value<uint16_t>(CONDITIONATTR_TICKSOUND, self.m_tickSound);
	archive.template value<uint16_t>(CONDITIONATTR_ADDSOUND, self.m_addSound);
	archive.template property<uint8_t>(CONDITIONATTR_PERSISTENT, true, self.m_persistent, [&self](auto read) {
		self.m_persistent = read != 0;
		return true;
	});
}

Condition::Condition(Key, ConditionId_t id, ConditionType_t type) :
	m_type(type), m_id(id), m_effect(conditions::makeEffect(conditions::ruleOf(type).effect)) { }

std::shared_ptr<Condition> Condition::create(ConditionType_t type, const ConditionOptions &options) {
	const auto &rule = conditions::ruleOf(type);
	if (!rule.exists()) {
		return nullptr;
	}
	auto condition = std::make_shared<Condition>(Key {}, options.source, type);
	condition->m_duration = isDamageType(type) ? 0 : options.duration;
	condition->m_endTime = condition->m_duration == -1 ? std::numeric_limits<int64_t>::max() : 0;
	condition->m_buff = options.buff;
	condition->m_subId = options.subId;
	condition->m_persistent = options.persistent && rule.canPersist;
	withEffect(condition->m_effect, [&options]<typename T>(T &effect) {
		if constexpr (conditions::HasCreate<T>) {
			effect.create(options.number);
		}
	});
	return condition;
}

std::shared_ptr<Condition> Condition::createDamage(ConditionType_t type, ConditionId_t source, uint32_t subId) {
	return isDamageType(type) ? create(type, { .source = source, .subId = subId }) : nullptr;
}

std::shared_ptr<Condition> Condition::createDamage(ConditionType_t type, ConditionId_t source, const DamageRange &range) {
	auto condition = createDamage(type, source);
	if (condition) {
		auto* damage = conditions::effectAs<conditions::DamageEffect>(condition->m_effect);
		damage->m_minimum = conditions::magnitude(range.minimum);
		damage->m_maximum = conditions::magnitude(range.maximum);
		damage->m_firstHit = conditions::magnitude(range.firstHit);
		damage->m_interval = conditions::magnitude(range.interval);
		damage->m_delayed = true;
	}
	return condition;
}

std::shared_ptr<Condition> Condition::createRegeneration(ConditionId_t source, const RegenerationValues &values) {
	auto condition = create(CONDITION_REGENERATION, { .source = source, .duration = -1 });
	const conditions::RegenerationEffect standard;
	RegenerationValues complete = values;
	complete.healthInterval = values.healthInterval != 0 ? values.healthInterval : standard.m_health.interval;
	complete.manaInterval = values.manaInterval != 0 ? values.manaInterval : standard.m_mana.interval;
	condition->setRegeneration(complete);
	return condition;
}

LoadedCondition Condition::load(PropStream &stream) {
	SavedIdentity identity;
	conditions::OrderedReader identityReader(stream);
	SavedIdentity::saved(identity, identityReader);
	if (!identityReader.complete() || !identity.isValid()) {
		return {};
	}

	auto condition = create(static_cast<ConditionType_t>(identity.type), {
																			 .source = static_cast<ConditionId_t>(identity.id),
																			 .duration = identity.duration,
																			 .buff = identity.buff,
																			 .subId = identity.subId,
																		 });
	conditions::FieldReader reader(stream);
	uint8_t attribute = 0;
	while (stream.read(attribute) && attribute != CONDITIONATTR_END) {
		reader.offer(attribute);
		saved(*condition, reader);
		withEffect(condition->m_effect, [&condition, &reader]<typename T>(T &effect) {
			if constexpr (conditions::HasSaved<T, conditions::FieldReader>) {
				T::saved(effect, condition->m_owner, reader);
			}
		});
		if (!reader.accepted()) {
			g_logger().error("[{}] discarded a condition of type {}: wrong attribute {}", __FUNCTION__, static_cast<int>(identity.type), static_cast<int>(attribute));
			return { LoadedCondition::Status::Discarded, nullptr };
		}
	}
	const EffectContext context(*condition, noCreature, nullptr);
	withEffect(condition->m_effect, [&context]<typename T>(T &effect) {
		if constexpr (conditions::HasLoaded<T>) {
			effect.loaded(context);
		}
	});
	return { LoadedCondition::Status::Loaded, std::move(condition) };
}

void Condition::save(PropWriteStream &stream) const {
	conditions::FieldWriter writer(stream);
	const SavedIdentity identity { static_cast<int8_t>(m_type), m_id, m_duration, m_buff, m_subId };
	SavedIdentity::saved(identity, writer);
	saved(*this, writer);
	withEffect(m_effect, [this, &writer]<typename T>(const T &effect) {
		if constexpr (conditions::HasSaved<T, conditions::FieldWriter>) {
			T::saved(effect, m_owner, writer);
		}
	});
}

std::shared_ptr<Condition> Condition::clone() const {
	return std::make_shared<Condition>(*this);
}

std::shared_ptr<Condition> Condition::cloneForAttack(ConditionType_t type, const AttackDetails &attack) const {
	auto copy = clone();
	copy->convertTo(type);
	copy->setDamageSource(attack.source);
	const bool reducesShieldAttack = copy->m_type == CONDITION_ATTRIBUTES && copy->m_subId == static_cast<uint32_t>(AttrSubId_t::ShieldAttackDebuff);
	if (reducesShieldAttack && attack.shieldAttackReduction) {
		copy->setShieldAttackReduction(static_cast<uint8_t>(std::clamp(*attack.shieldAttackReduction, 0, 50)));
	}
	if (attack.caster) {
		copy->setParameter(CONDITION_PARAM_OWNER, static_cast<int32_t>(attack.caster->getID()));
		copy->setCasterPosition(attack.caster->getPosition());
	}
	return copy;
}

bool Condition::convertTo(ConditionType_t type) {
	if (type == m_type) {
		return true;
	}
	const auto &rule = conditions::ruleOf(type);
	if (isRunning() || !rule.exists() || rule.effect != m_effect.index()) {
		return false;
	}
	m_type = type;
	return true;
}

bool Condition::setParameter(int32_t parameter, int32_t value) {
	switch (parameter) {
		case CONDITION_PARAM_OWNER:
			m_owner = static_cast<uint32_t>(value);
			return true;
		case CONDITION_PARAM_TICKS:
			m_duration = value;
			return true;
		case CONDITION_PARAM_BUFF_SPELL:
			m_buff = value != 0;
			return true;
		case CONDITION_PARAM_SUBID:
			m_subId = static_cast<uint32_t>(value);
			return true;
		case CONDITION_PARAM_SOUND_TICK:
			m_tickSound = static_cast<uint16_t>(value);
			return true;
		case CONDITION_PARAM_SOUND_ADD:
			m_addSound = static_cast<uint16_t>(value);
			return true;
		case CONDITION_PARAM_DRAIN_BODY:
			m_drainBodyStage = conditions::saturate<uint8_t>(value);
			return true;
		case CONDITION_PARAM_SPEED:
			// The sign chooses between haste and paralysis. A running condition cannot change its type.
			if (auto* speed = conditions::effectAs<conditions::SpeedEffect>(m_effect); speed && convertTo(value > 0 ? CONDITION_HASTE : CONDITION_PARALYZE)) {
				speed->m_amount = value;
				return true;
			}
			return false;
		default: {
			const EffectContext context(*this, noCreature, nullptr);
			return withEffect(m_effect, [&context, parameter, value]<typename T>(T &effect) {
				if constexpr (conditions::HasSetParameter<T>) {
					return effect.setParameter(context, parameter, value);
				} else {
					return false;
				}
			});
		}
	}
}

bool Condition::setCasterPosition(const Position &position) {
	auto* fear = conditions::effectAs<conditions::FearEffect>(m_effect);
	if (fear) {
		fear->m_caster = position;
	}
	return fear != nullptr;
}

bool Condition::setSpeedFormula(float minimumFactor, float minimumBonus, float maximumFactor, float maximumBonus) {
	auto* speed = conditions::effectAs<conditions::SpeedEffect>(m_effect);
	if (speed) {
		speed->m_formula = { minimumFactor, minimumBonus, maximumFactor, maximumBonus };
	}
	return speed != nullptr;
}

bool Condition::setLook(const Outfit_t &look) {
	auto* effect = conditions::effectAs<conditions::LookEffect>(m_effect);
	if (effect) {
		effect->setLook(look);
	}
	return effect != nullptr;
}

bool Condition::setMonsterLook(const std::string &monsterName) {
	auto* effect = conditions::effectAs<conditions::LookEffect>(m_effect);
	if (effect) {
		effect->m_monsterName = monsterName;
	}
	return effect != nullptr;
}

bool Condition::addDamage(int32_t rounds, int32_t interval, int32_t value) {
	auto* damage = conditions::effectAs<conditions::DamageEffect>(m_effect);
	return damage && damage->addHits(EffectContext(*this, noCreature, nullptr), rounds, interval, value);
}

void Condition::spreadDamage(int32_t total, int32_t firstHit, int32_t interval) {
	for (const int32_t size : generateDamageHits(total, firstHit)) {
		addDamage(1, interval, -size);
	}
}

bool Condition::setRegeneration(const RegenerationValues &values) {
	auto* regeneration = conditions::effectAs<conditions::RegenerationEffect>(m_effect);
	if (regeneration) {
		regeneration->m_health.take({ .interval = values.healthInterval, .amount = values.health });
		regeneration->m_mana.take({ .interval = values.manaInterval, .amount = values.mana });
	}
	return regeneration != nullptr;
}

bool Condition::setDamageSource(SpellType_t source) {
	auto* damage = conditions::effectAs<conditions::DamageEffect>(m_effect);
	return damage && damage->setSource(source);
}

bool Condition::setShieldAttackReduction(uint8_t reduction) {
	auto* modifiers = conditions::effectAs<conditions::ModifierEffect>(m_effect);
	if (!modifiers || !modifiers->setShieldReduction(reduction)) {
		return false;
	}
	++m_revision;
	return true;
}

void Condition::setDuration(int32_t duration) {
	m_duration = duration;
	m_endTime = duration == -1 ? std::numeric_limits<int64_t>::max() : OTSYS_TIME() + duration;
}

void Condition::extendDuration(int64_t time) {
	if (!isPermanent()) {
		setDuration(conditions::saturate<int32_t>(m_duration + time));
	}
}

PlayerIconSet Condition::getIcons() const {
	PlayerIconSet icons;
	const auto &rule = conditions::ruleOf(m_type);
	if (rule.iconsBySubId > 0) {
		if (m_subId >= 1 && m_subId <= rule.iconsBySubId) {
			icons.set(static_cast<size_t>(rule.icon) + m_subId - 1);
		}
	} else {
		const PlayerIcon icon = withEffect(m_effect, [&rule]<typename T>(const T &effect) {
			if constexpr (conditions::HasIcon<T>) {
				return effect.icon(rule.icon);
			} else {
				return rule.icon;
			}
		});
		if (icon != conditions::ConditionRule::noIcon) {
			icons.set(static_cast<size_t>(icon));
		}
	}
	if (m_buff) {
		icons.set(static_cast<size_t>(PlayerIcon::PartyBuff));
	}
	return icons;
}

int32_t Condition::getTotalDamage() const {
	const auto* damage = conditions::effectAs<conditions::DamageEffect>(m_effect);
	return damage ? damage->total() : 0;
}

bool Condition::disablesDefense() const {
	const auto* modifiers = conditions::effectAs<conditions::ModifierEffect>(m_effect);
	return modifiers && modifiers->disablesDefense();
}

uint8_t Condition::getShieldAttackReduction() const {
	const auto* modifiers = conditions::effectAs<conditions::ModifierEffect>(m_effect);
	return modifiers ? modifiers->shieldReduction() : uint8_t { 0 };
}

bool Condition::isSaved() const {
	return m_persistent || (!isPermanent() && (m_id == CONDITIONID_DEFAULT || m_id == CONDITIONID_COMBAT));
}

bool Condition::leavesOnDeath(bool withoutSkillLoss) const {
	if (!isSaved()) {
		return false;
	}
	return withoutSkillLoss || (!m_persistent && !isPermanent() && !conditions::ruleOf(m_type).keptOnDeath);
}

bool Condition::isInTime() const {
	return isPermanent() || m_endTime >= OTSYS_TIME();
}

bool Condition::isDamageType(ConditionType_t type) {
	return conditions::ruleOf(type).effect == conditions::effectIndex<conditions::DamageEffect>();
}

bool Condition::start(const std::shared_ptr<Creature> &creature, ConditionSet &set) {
	if (isPermanent() || m_duration > 0) {
		setDuration(m_duration);
	}
	m_running.value = true;
	const EffectContext context(*this, creature, &set);
	const bool started = withEffect(m_effect, [&context]<typename T>(T &effect) {
		if constexpr (conditions::HasStart<T>) {
			return effect.start(context);
		} else {
			return true;
		}
	});
	if (!started) {
		m_running.value = false;
	}
	return isRunning();
}

bool Condition::tick(const std::shared_ptr<Creature> &creature, uint32_t elapsed, ConditionSet &set) {
	const EffectContext context(*this, creature, &set);
	const auto clock = withEffect(m_effect, [&context, elapsed]<typename T>(T &effect) {
		if constexpr (conditions::HasTick<T>) {
			return effect.tick(context, elapsed);
		} else {
			return conditions::Clock::Runs;
		}
	});
	if (!isRunning() || isPermanent()) {
		return true;
	}
	if (clock == conditions::Clock::Stands) {
		m_endTime += m_duration > 0 ? elapsed : 0;
	} else {
		m_duration = static_cast<int32_t>(std::max<int64_t>(static_cast<int64_t>(m_duration) - elapsed, 0));
	}
	if (!isInTime()) {
		return false;
	}
	playSound(creature, m_tickSound);
	return true;
}

bool Condition::acceptsDuration(int32_t duration) const {
	switch (conditions::ruleOf(m_type).refresh) {
		case conditions::RefreshPolicy::Always:
			return true;
		case conditions::RefreshPolicy::AnyDuration:
			return !isPermanent() || duration <= 0;
		case conditions::RefreshPolicy::NotEarlier:
			break;
	}
	if (isPermanent() && duration > 0) {
		return false;
	}
	return duration < 0 || m_endTime <= OTSYS_TIME() + duration;
}

bool Condition::refresh(const std::shared_ptr<Creature> &creature, const Condition &other, ConditionSet* set) {
	if (other.m_type != m_type) {
		return false;
	}
	const EffectContext context(*this, creature, set);
	return withEffect(m_effect, [this, &creature, &other, &context]<typename T>(T &effect) {
		const auto* from = conditions::effectAs<T>(other.m_effect);
		if (!from || (conditions::NeedsCreature<T> && !creature)) {
			return false;
		}
		// The server can remove this condition while the effect decides.
		const bool wasRunning = isRunning();
		bool admitted = true;
		if constexpr (conditions::HasAdmit<T>) {
			admitted = effect.admit(context, other, *from);
		}
		const bool accepted = admitted && isRunning() == wasRunning && acceptsDuration(other.m_duration);
		if (accepted) {
			setDuration(other.m_duration);
			++m_revision;
			if constexpr (conditions::HasRenew<T>) {
				effect.renew(context, other, *from);
			}
			if (conditions::ruleOf(m_type).playsAddSound) {
				playSound(creature, m_addSound);
			}
		}
		if constexpr (conditions::HasRefreshed<T>) {
			effect.refreshed(context);
		}
		return accepted;
	});
}

void Condition::end(const std::shared_ptr<Creature> &creature, ConditionSet &set) {
	m_running.value = false;
	const EffectContext context(*this, creature, &set);
	withEffect(m_effect, [&context]<typename T>(T &effect) {
		if constexpr (conditions::HasEnd<T>) {
			effect.end(context);
		}
	});
}

void Condition::restore(const std::shared_ptr<Creature> &creature, ConditionSet &set) {
	if (!isRunning()) {
		return;
	}
	const EffectContext context(*this, creature, &set);
	withEffect(m_effect, [&context]<typename T>(T &effect) {
		if constexpr (conditions::HasRestore<T>) {
			effect.restore(context);
		}
	});
}

void Condition::playSound(const std::shared_ptr<Creature> &creature, uint16_t sound) {
	if (creature && sound != SILENCE) {
		g_game().sendSingleSoundEffect(creature->getPosition(), static_cast<SoundEffect_t>(sound), creature);
	}
}
