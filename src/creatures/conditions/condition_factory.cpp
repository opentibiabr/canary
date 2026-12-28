/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/conditions/condition.hpp"

#include "creatures/conditions/appearance.hpp"
#include "creatures/conditions/attributes.hpp"
#include "creatures/conditions/cooldowns.hpp"
#include "creatures/conditions/damage.hpp"
#include "creatures/conditions/feared.hpp"
#include "creatures/conditions/generic.hpp"
#include "creatures/conditions/regeneration.hpp"
#include "creatures/conditions/speed.hpp"
#include "io/fileloader.hpp"
#include "utils/object_pool.hpp"

std::shared_ptr<ConditionDamage> Condition::createDamageCondition(ConditionId_t id, ConditionType_t type, bool buff /* = false*/, uint32_t subId /* = 0*/) {
	switch (type) {
		case CONDITION_POISON:
		case CONDITION_FIRE:
		case CONDITION_ENERGY:
		case CONDITION_DROWN:
		case CONDITION_FREEZING:
		case CONDITION_DAZZLED:
		case CONDITION_CURSED:
		case CONDITION_BLEEDING:
			return ObjectPool<ConditionDamage, 1024>::allocateShared(id, type, buff, subId);

		default:
			return nullptr;
	}
}

std::shared_ptr<Condition> Condition::createCondition(ConditionId_t id, ConditionType_t type, int32_t ticks, int32_t param /* = 0*/, bool buff /* = false*/, uint32_t subId /* = 0*/, bool isPersistent /* = false*/) {
	if (const auto damageCondition = createDamageCondition(id, type, buff, subId)) {
		return damageCondition;
	}

	switch (type) {
		case CONDITION_HASTE:
		case CONDITION_PARALYZE:
			return ObjectPool<ConditionSpeed, 1024>::allocateShared(id, type, ticks, buff, subId, param);

		case CONDITION_INVISIBLE:
			return ObjectPool<ConditionInvisible, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_OUTFIT:
			return ObjectPool<ConditionOutfit, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_LIGHT:
			return ObjectPool<ConditionLight, 1024>::allocateShared(id, type, ticks, buff, subId, param & 0xFF, (param & 0xFF00) >> 8);

		case CONDITION_REGENERATION:
			return ObjectPool<ConditionRegeneration, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_SOUL:
			return ObjectPool<ConditionSoul, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_LESSERHEX:
		case CONDITION_INTENSEHEX:
		case CONDITION_GREATERHEX:
		case CONDITION_MENTOROTHER:
		case CONDITION_ATTRIBUTES:
			return ObjectPool<ConditionAttributes, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_SPELLCOOLDOWN:
			return ObjectPool<ConditionSpellCooldown, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_SPELLGROUPCOOLDOWN:
			return ObjectPool<ConditionSpellGroupCooldown, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_MANASHIELD:
			return ObjectPool<ConditionManaShield, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_FEARED:
			return ObjectPool<ConditionFeared, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_SERENE:
			return ObjectPool<ConditionSerene, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_ROOTED:
		case CONDITION_INFIGHT:
		case CONDITION_DRUNK:
		case CONDITION_EXHAUST:
		case CONDITION_EXHAUST_COMBAT:
		case CONDITION_EXHAUST_HEAL:
		case CONDITION_MUTED:
		case CONDITION_CHANNELMUTEDTICKS:
		case CONDITION_YELLTICKS:
		case CONDITION_POWERLESS:
		case CONDITION_PACIFIED:
			return ObjectPool<ConditionGeneric, 1024>::allocateShared(id, type, ticks, buff, subId);

		case CONDITION_BAKRAGORE:
			return ObjectPool<ConditionGeneric, 1024>::allocateShared(id, type, ticks, buff, subId, isPersistent);

		case CONDITION_GOSHNARTAINT:
			return ObjectPool<ConditionGeneric, 1024>::allocateShared(id, type, ticks, buff, subId);

		default:
			return nullptr;
	}
}

std::shared_ptr<Condition> Condition::createCondition(PropStream &propStream) {
	uint8_t attr;
	if (!propStream.read<uint8_t>(attr) || attr != CONDITIONATTR_TYPE) {
		return nullptr;
	}

	int8_t type;
	if (!propStream.read<int8_t>(type)) {
		return nullptr;
	}

	if (!propStream.read<uint8_t>(attr) || attr != CONDITIONATTR_ID) {
		return nullptr;
	}

	uint32_t id;
	if (!propStream.read<uint32_t>(id)) {
		return nullptr;
	}

	if (!propStream.read<uint8_t>(attr) || attr != CONDITIONATTR_TICKS) {
		return nullptr;
	}

	uint32_t ticks;
	if (!propStream.read<uint32_t>(ticks)) {
		return nullptr;
	}

	if (!propStream.read<uint8_t>(attr) || attr != CONDITIONATTR_ISBUFF) {
		return nullptr;
	}

	uint8_t buff;
	if (!propStream.read<uint8_t>(buff)) {
		return nullptr;
	}

	if (!propStream.read<uint8_t>(attr) || attr != CONDITIONATTR_SUBID) {
		return nullptr;
	}

	uint32_t subId;
	if (!propStream.read<uint32_t>(subId)) {
		return nullptr;
	}

	return createCondition(static_cast<ConditionId_t>(id), static_cast<ConditionType_t>(type), ticks, 0, buff != 0, subId);
}
