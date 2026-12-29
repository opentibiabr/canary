/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/functions/creatures/combat/condition_functions.hpp"

#include "creatures/conditions/condition.hpp"
#include "enums/player_icons.hpp"
#include "lua/functions/lua_functions_loader.hpp"

namespace {
	// Every method works on the condition in the first position. The action pushes the one result of the method.
	// Without a condition the result is nil.
	template <typename Action>
	int withCondition(lua_State* L, const Action &action) {
		if (const auto condition = Lua::getUserdataShared<Condition>(L, 1, "Condition")) {
			action(*condition);
		} else {
			lua_pushnil(L);
		}
		return 1;
	}

	// The setters tell the scripts true when they work, and nil when they do not.
	void pushDone(lua_State* L, bool done) {
		if (done) {
			lua_pushboolean(L, 1);
		} else {
			lua_pushnil(L);
		}
	}

	// Gives a new condition to the script, or nil when it could not be created.
	void pushNew(lua_State* L, std::shared_ptr<Condition> condition) {
		if (condition) {
			Lua::pushSharedUserdata<Condition>(L, std::move(condition));
		} else {
			lua_pushnil(L);
		}
	}

	template <auto Getter>
	int conditionNumber(lua_State* L) {
		return withCondition(L, [L](const Condition &condition) {
			lua_pushnumber(L, static_cast<lua_Number>((condition.*Getter)()));
		});
	}

	int conditionIcons(lua_State* L) {
		return withCondition(L, [L](const Condition &condition) {
			const auto icons = condition.getIcons();
			lua_newtable(L);
			for (int position = 0; const auto &[icon, name] : magic_enum::enum_entries<PlayerIcon>()) {
				const auto bit = static_cast<size_t>(icon);
				if (bit < icons.size() && icons.test(bit)) {
					lua_pushlstring(L, name.data(), name.size());
					lua_rawseti(L, -2, ++position);
				}
			}
		});
	}

	int conditionClone(lua_State* L) {
		return withCondition(L, [L](const Condition &condition) {
			pushNew(L, condition.clone());
		});
	}

	int conditionSetTicks(lua_State* L) {
		return withCondition(L, [L](Condition &condition) {
			condition.setDuration(Lua::getNumber<int32_t>(L, 2));
			pushDone(L, true);
		});
	}

	int conditionSetParameter(lua_State* L) {
		return withCondition(L, [L](Condition &condition) {
			const auto parameter = Lua::getNumber<ConditionParam_t>(L, 2);
			const int32_t value = Lua::isBoolean(L, 3) ? static_cast<int32_t>(Lua::getBoolean(L, 3)) : Lua::getNumber<int32_t>(L, 3);
			condition.setParameter(parameter, value);
			// A parameter that this type does not use is ignored. It is not an error for the script.
			pushDone(L, true);
		});
	}

	int conditionSetFormula(lua_State* L) {
		return withCondition(L, [L](Condition &condition) {
			const auto factor = [L](int position) {
				return Lua::getNumber<float>(L, position);
			};
			pushDone(L, condition.setSpeedFormula(factor(2), factor(3), factor(4), factor(5)));
		});
	}

	// Reads an outfit given as separate numbers. The ones that are missing stay 0.
	Outfit_t readOutfitNumbers(lua_State* L) {
		Outfit_t outfit;
		auto read = [L, position = 2](auto &... parts) mutable {
			((parts = Lua::getNumber<std::remove_reference_t<decltype(parts)>>(L, position++)), ...);
		};
		read(outfit.lookTypeEx, outfit.lookType);
		read(outfit.lookHead, outfit.lookBody, outfit.lookLegs, outfit.lookFeet, outfit.lookAddons);
		read(outfit.lookMount, outfit.lookMountHead, outfit.lookMountBody, outfit.lookMountLegs, outfit.lookMountFeet);
		read(outfit.lookFamiliarsType, outfit.lookWing, outfit.lookAura, outfit.lookEffect, outfit.lookShader);
		return outfit;
	}

	int conditionSetOutfit(lua_State* L) {
		return withCondition(L, [L](Condition &condition) {
			pushDone(L, condition.setLook(Lua::isTable(L, 2) ? Lua::getOutfit(L, 2) : readOutfitNumbers(L)));
		});
	}

	int conditionAddDamage(lua_State* L) {
		return withCondition(L, [L](Condition &condition) {
			if (!Condition::isDamageType(condition.getType())) {
				lua_pushnil(L);
				return;
			}
			const auto rounds = Lua::getNumber<int32_t>(L, 2);
			const auto interval = Lua::getNumber<int32_t>(L, 3);
			const auto value = Lua::getNumber<int32_t>(L, 4);
			Lua::pushBoolean(L, condition.addDamage(rounds, interval, value));
		});
	}

	int createCondition(lua_State* L) {
		if (const auto type = Lua::getNumber<ConditionType_t>(L, 2); type != CONDITION_NONE) {
			const auto source = Lua::getNumber<ConditionId_t>(L, 3, CONDITIONID_COMBAT);
			const auto subId = Lua::getNumber<uint32_t>(L, 4, 0);
			pushNew(L, Condition::create(type, { .source = source, .subId = subId, .persistent = Lua::getBoolean(L, 5, false) }));
		} else {
			// The script receives its last argument back.
			Lua::reportErrorFunc("Invalid condition type");
		}
		return 1;
	}
}

void ConditionFunctions::init(lua_State* L) {
	/***
	 * @class Condition
	 * @overload fun(conditionType: integer, conditionId?: integer, subId?: integer, isPersistent?: boolean): Condition?
	 */
	Lua::registerSharedClass<Condition>(L, "", createCondition);
	Lua::registerMetaMethod(L, "Condition", "__eq", Lua::luaUserdataCompare);
	/***
	 * @function Condition.delete
	 * @return nil
	 */
	Lua::registerMethod(L, "Condition", "delete", Lua::luaSharedPtrGarbageCollection<Condition>);

	/***
	 * @function Condition:getId
	 * @return number|nil
	 */
	Lua::registerMethod(L, "Condition", "getId", conditionNumber<&Condition::getId>);
	/***
	 * @function Condition:getSubId
	 * @return number|nil
	 */
	Lua::registerMethod(L, "Condition", "getSubId", conditionNumber<&Condition::getSubId>);
	/***
	 * @function Condition:getType
	 * @return number|nil
	 */
	Lua::registerMethod(L, "Condition", "getType", conditionNumber<&Condition::getType>);
	/***
	 * @function Condition:getTicks
	 * @return number|nil
	 */
	Lua::registerMethod(L, "Condition", "getTicks", conditionNumber<&Condition::getDuration>);
	/***
	 * @function Condition:getEndTime
	 * @return number|nil
	 */
	Lua::registerMethod(L, "Condition", "getEndTime", conditionNumber<&Condition::getEndTime>);
	/***
	 * @function Condition:getIcons
	 * @return string[]|nil
	 */
	Lua::registerMethod(L, "Condition", "getIcons", conditionIcons);
	/***
	 * @function Condition:clone
	 * @return Condition|nil
	 */
	Lua::registerMethod(L, "Condition", "clone", conditionClone);

	/***
	 * @function Condition:setTicks
	 * @param ticks number
	 * @return boolean|nil
	 */
	Lua::registerMethod(L, "Condition", "setTicks", conditionSetTicks);
	/***
	 * @function Condition:setParameter
	 * @param key integer
	 * @param value boolean|number
	 * @return boolean|nil
	 */
	Lua::registerMethod(L, "Condition", "setParameter", conditionSetParameter);
	/***
	 * @function Condition:setFormula
	 * @param mina number
	 * @param minb number
	 * @param maxa number
	 * @param maxb number
	 * @return boolean|nil
	 */
	Lua::registerMethod(L, "Condition", "setFormula", conditionSetFormula);
	/***
	 * @function Condition:setOutfit
	 * @param outfitOrLookTypeEx table|number
	 * @param lookType? number
	 * @param lookHead? number
	 * @param lookBody? number
	 * @param lookLegs? number
	 * @param lookFeet? number
	 * @param lookAddons? number
	 * @param lookMount? number
	 * @param lookMountHead? number
	 * @param lookMountBody? number
	 * @param lookMountLegs? number
	 * @param lookMountFeet? number
	 * @param lookFamiliarsType? number
	 * @param lookWing? number
	 * @param lookAura? number
	 * @param lookEffect? number
	 * @param lookShader? number
	 * @return boolean|nil
	 */
	Lua::registerMethod(L, "Condition", "setOutfit", conditionSetOutfit);
	/***
	 * @function Condition:addDamage
	 * @param rounds number
	 * @param time number
	 * @param value number
	 * @return boolean|nil
	 */
	Lua::registerMethod(L, "Condition", "addDamage", conditionAddDamage);
}
