/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "condition_test_helpers.hpp"

using namespace condition_test;

namespace {
	struct Sample {
		std::string name;
		std::shared_ptr<Condition> condition;
		Bytes expected;
	};

	Bytes attributesBytes(const Header &values, const std::array<int32_t, 13> &skills, const std::array<int32_t, 5> &stats, const std::array<int32_t, 7> &buffs, const std::array<int32_t, 14> &absorbs, const std::array<int32_t, 14> &increases, int8_t charmChance, uint8_t shieldReduction) {
		auto bytes = header(values);
		for (const auto value : skills) {
			bytes.attribute(22).add(value);
		}
		for (const auto value : stats) {
			bytes.attribute(23).add(value);
		}
		for (const auto value : buffs) {
			bytes.attribute(24).add(value);
		}
		bytes.attribute(32);
		for (uint8_t i = 0; i < 14; ++i) {
			bytes.add(i).add(absorbs[i]);
		}
		bytes.attribute(33);
		for (uint8_t i = 0; i < 14; ++i) {
			bytes.add(i).add(increases[i]);
		}
		bytes.attribute(34).add(charmChance);
		if (shieldReduction != 0) {
			bytes.attribute(37).add(shieldReduction);
		}
		return bytes;
	}

	// One condition of each effect that can be saved, with the exact bytes written for it.
	std::vector<Sample> samples() {
		std::vector<Sample> list;

		auto generic = Condition::create(CONDITION_DRUNK, { .source = CONDITIONID_DEFAULT, .duration = 60000, .buff = true, .subId = 9 });
		generic->setParameter(CONDITION_PARAM_SOUND_TICK, 1234);
		generic->setParameter(CONDITION_PARAM_SOUND_ADD, 4321);
		list.push_back({ "generic", generic, header({ .type = 12, .id = -1, .ticks = 60000, .buff = 1, .subId = 9, .tickSound = 1234, .addSound = 4321 }) });

		list.push_back({ "bakragore", Condition::create(CONDITION_BAKRAGORE, { .source = CONDITIONID_DEFAULT, .duration = -1, .subId = 3, .persistent = true }), header({ .type = 34, .id = -1, .ticks = -1, .subId = 3, .persistent = 1 }) });
		list.push_back({ "serene", Condition::create(CONDITION_SERENE, { .source = CONDITIONID_COMBAT, .duration = 7000 }), header({ .type = 38, .ticks = 7000 }) });
		list.push_back({ "invisible", Condition::create(CONDITION_INVISIBLE, { .source = CONDITIONID_COMBAT, .duration = 200000 }), header({ .type = 8, .ticks = 200000 }) });
		list.push_back({ "feared", Condition::create(CONDITION_FEARED, { .source = CONDITIONID_COMBAT, .duration = 6000 }), header({ .type = 30, .ticks = 6000 }) });
		list.push_back({ "spell cooldown", Condition::create(CONDITION_SPELLCOOLDOWN, { .source = CONDITIONID_DEFAULT, .duration = 40000, .subId = 141 }), header({ .type = 27, .id = -1, .ticks = 40000, .subId = 141 }) });
		list.push_back({ "spell group cooldown", Condition::create(CONDITION_SPELLGROUPCOOLDOWN, { .source = CONDITIONID_DEFAULT, .duration = 2000, .subId = 2 }), header({ .type = 28, .id = -1, .ticks = 2000, .subId = 2 }) });

		const auto attributes = Condition::create(CONDITION_ATTRIBUTES, { .source = CONDITIONID_COMBAT, .duration = 10000, .subId = 5 });
		const std::vector<std::pair<ConditionParam_t, int32_t>> attributeParams {
			{ CONDITION_PARAM_SKILL_FIST, 1 },
			{ CONDITION_PARAM_SKILL_CLUB, 2 },
			{ CONDITION_PARAM_SKILL_SWORD, 3 },
			{ CONDITION_PARAM_SKILL_AXE, 4 },
			{ CONDITION_PARAM_SKILL_DISTANCE, 5 },
			{ CONDITION_PARAM_SKILL_SHIELD, -6 },
			{ CONDITION_PARAM_SKILL_FISHING, 7 },
			{ CONDITION_PARAM_SKILL_CRITICAL_HIT_CHANCE, 8 },
			{ CONDITION_PARAM_SKILL_CRITICAL_HIT_DAMAGE, 9 },
			{ CONDITION_PARAM_SKILL_LIFE_LEECH_CHANCE, 10 },
			{ CONDITION_PARAM_SKILL_LIFE_LEECH_AMOUNT, 11 },
			{ CONDITION_PARAM_SKILL_MANA_LEECH_CHANCE, 12 },
			{ CONDITION_PARAM_SKILL_MANA_LEECH_AMOUNT, 13 },
			{ CONDITION_PARAM_STAT_MAXHITPOINTS, 100 },
			{ CONDITION_PARAM_STAT_MAXMANAPOINTS, 200 },
			{ CONDITION_PARAM_STAT_MAGICPOINTS, 3 },
			{ CONDITION_PARAM_CHARM_CHANCE_MODIFIER, -4 },
		};
		for (const auto &[param, value] : attributeParams) {
			EXPECT_TRUE(attributes->setParameter(param, value));
		}
		attributes->setShieldAttackReduction(15);
		list.push_back({ "attributes", attributes, attributesBytes({ .type = 20, .ticks = 10000, .subId = 5 }, { 1, 2, 3, 4, 5, -6, 7, 8, 9, 10, 11, 12, 13 }, { 100, 200, 0, 3, 0 }, {}, {}, {}, -4, 15) });

		auto regeneration = Condition::create(CONDITION_REGENERATION, { .source = CONDITIONID_DEFAULT, .duration = 90000 });
		regeneration->setParameter(CONDITION_PARAM_HEALTHGAIN, 20);
		regeneration->setParameter(CONDITION_PARAM_HEALTHTICKS, 3000);
		regeneration->setParameter(CONDITION_PARAM_MANAGAIN, 40);
		regeneration->setParameter(CONDITION_PARAM_MANATICKS, 4000);
		auto regenerationBytes = header({ .type = 14, .id = -1, .ticks = 90000 });
		regenerationBytes.attribute(4).add<uint32_t>(3000);
		regenerationBytes.attribute(5).add<uint32_t>(20);
		regenerationBytes.attribute(6).add<uint32_t>(4000);
		regenerationBytes.attribute(7).add<uint32_t>(40);
		list.push_back({ "regeneration", regeneration, regenerationBytes });

		auto soul = Condition::create(CONDITION_SOUL, { .source = CONDITIONID_DEFAULT, .duration = 240000 });
		soul->setParameter(CONDITION_PARAM_SOULGAIN, 1);
		soul->setParameter(CONDITION_PARAM_SOULTICKS, 15000);
		auto soulBytes = header({ .type = 15, .id = -1, .ticks = 240000 });
		soulBytes.attribute(21).add<uint32_t>(1);
		soulBytes.attribute(20).add<uint32_t>(15000);
		list.push_back({ "soul", soul, soulBytes });

		auto manaShield = Condition::create(CONDITION_MANASHIELD, { .source = CONDITIONID_COMBAT, .duration = 180000 });
		manaShield->setParameter(CONDITION_PARAM_MANASHIELD, 700);
		auto manaShieldBytes = header({ .type = 10, .ticks = 180000 });
		manaShieldBytes.attribute(29).add<uint32_t>(700);
		list.push_back({ "mana shield", manaShield, manaShieldBytes });

		auto damage = Condition::createDamage(CONDITION_FIRE, CONDITIONID_COMBAT);
		damage->setParameter(CONDITION_PARAM_DELAYED, 1);
		damage->setParameter(CONDITION_PARAM_OWNER, 77);
		damage->setDamageSource(SPELL_RUNE);
		damage->addDamage(1, 2000, -20);
		damage->addDamage(2, 3000, -10);
		auto damageBytes = header({ .type = 2, .ticks = 8000 });
		damageBytes.attribute(8).add<uint8_t>(1);
		damageBytes.attribute(26).add<int32_t>(0);
		damageBytes.attribute(9).add<uint32_t>(77);
		damageBytes.attribute(36).add<uint8_t>(2);
		// Time left, value and interval of each hit.
		damageBytes.attribute(10).add<int32_t>(2000).add<int32_t>(-20).add<int32_t>(2000);
		damageBytes.attribute(10).add<int32_t>(3000).add<int32_t>(-10).add<int32_t>(3000);
		damageBytes.attribute(10).add<int32_t>(3000).add<int32_t>(-10).add<int32_t>(3000);
		list.push_back({ "damage", damage, damageBytes });

		// Owner and spell type are written only when they are set.
		auto plainDamage = Condition::createDamage(CONDITION_POISON, CONDITIONID_COMBAT);
		plainDamage->addDamage(1, 4000, -5);
		auto plainDamageBytes = header({ .type = 1, .ticks = 4000 });
		plainDamageBytes.attribute(8).add<uint8_t>(0);
		plainDamageBytes.attribute(26).add<int32_t>(0);
		plainDamageBytes.attribute(10).add<int32_t>(4000).add<int32_t>(-5).add<int32_t>(4000);
		list.push_back({ "damage without owner", plainDamage, plainDamageBytes });

		const auto speed = Condition::create(CONDITION_PARALYZE, { .source = CONDITIONID_COMBAT, .duration = 20000, .number = -150 });
		speed->setSpeedFormula(-1.0f, 0.5f, -0.25f, 2.0f);
		speed->setParameter(CONDITION_PARAM_OWNER, 88);
		auto speedBytes = header({ .type = 6, .ticks = 20000 });
		speedBytes.attribute(11).add<int32_t>(-150);
		speedBytes.attribute(12).add(-1.0f);
		speedBytes.attribute(13).add(0.5f);
		speedBytes.attribute(14).add(-0.25f);
		speedBytes.attribute(15).add(2.0f);
		speedBytes.attribute(9).add<uint32_t>(88);
		list.push_back({ "speed", speed, speedBytes });

		auto light = Condition::create(CONDITION_LIGHT, { .source = CONDITIONID_COMBAT, .duration = 370000, .number = (215 << 8) | 6 });
		auto lightBytes = header({ .type = 9, .ticks = 370000 });
		lightBytes.attribute(16).add<uint32_t>(215);
		lightBytes.attribute(17).add<uint32_t>(6);
		lightBytes.attribute(18).add<uint32_t>(0);
		lightBytes.attribute(19).add<uint32_t>(0);
		list.push_back({ "light", light, lightBytes });

		return list;
	}
} // namespace

TEST(ConditionSerializationTest, WritesTheStoredFormat) {
	for (const auto &sample : samples()) {
		SCOPED_TRACE(sample.name);
		EXPECT_EQ(hex(sample.expected.data()), hex(save(sample.condition)));
	}
}

TEST(ConditionSerializationTest, LoadsWhatWasSaved) {
	for (auto &sample : samples()) {
		SCOPED_TRACE(sample.name);
		const auto loaded = load(sample.expected.end().data());
		ASSERT_TRUE(loaded);
		const Condition &original = *sample.condition;
		const Condition &copy = *loaded;
		EXPECT_EQ(original.getType(), copy.getType());
		EXPECT_EQ(original.getDuration(), copy.getDuration());
		EXPECT_EQ(hex(save(sample.condition)), hex(save(loaded)));
	}
}

TEST(ConditionSerializationTest, LoadsAListOfConditions) {
	auto list = samples();
	std::string stored;
	for (auto &sample : list) {
		stored += sample.expected.end().data();
	}

	PropStream stream;
	stream.init(stored.data(), stored.size());
	for (const auto &sample : list) {
		SCOPED_TRACE(sample.name);
		const auto loaded = Condition::load(stream);
		ASSERT_EQ(LoadedCondition::Status::Loaded, loaded.status);
		EXPECT_EQ(hex(save(sample.condition)), hex(save(loaded.condition)));
	}
	EXPECT_EQ(0u, stream.size());
	EXPECT_EQ(LoadedCondition::Status::Stop, Condition::load(stream).status);
}

TEST(ConditionSerializationTest, RejectsDataCutInsideAnAttribute) {
	for (auto &sample : samples()) {
		const auto &bytes = sample.expected.end();
		const auto &starts = bytes.attributeStarts();
		for (size_t size = 0; size < bytes.data().size(); ++size) {
			SCOPED_TRACE(fmt::format("{} cut at byte {}", sample.name, size));
			const auto position = std::ranges::find(starts, size);
			// The first five attributes identify the condition, so they are required. After them, the end of the data is
			// accepted between two attributes.
			const bool accepted = position != starts.end() && std::distance(starts.begin(), position) >= 5;
			EXPECT_EQ(accepted, load(bytes.data().substr(0, size)) != nullptr);
		}
	}
}

TEST(ConditionSerializationTest, RejectsInvalidData) {
	const auto drunk = header({ .type = 12, .ticks = 1000 });
	ASSERT_TRUE(load(Bytes(drunk).end().data()));

	EXPECT_FALSE(load(Bytes(drunk).attribute(200).add<uint32_t>(1).end().data())) << "unknown attribute";
	EXPECT_FALSE(load(Bytes(drunk).attribute(29).add<uint32_t>(1).end().data())) << "attribute of another type";
	EXPECT_FALSE(load(header({ .type = 0, .ticks = 1000 }).end().data())) << "no condition";
	EXPECT_FALSE(load(header({ .type = 37, .ticks = 1000 }).end().data())) << "type that does not exist";

	const auto fire = header({ .type = 2 });
	EXPECT_TRUE(load(Bytes(fire).attribute(36).add<uint8_t>(2).end().data()));
	EXPECT_FALSE(load(Bytes(fire).attribute(36).add<uint8_t>(3).end().data())) << "spell type out of range";

	const auto attributes = header({ .type = 20, .ticks = 1000 });
	EXPECT_TRUE(load(Bytes(attributes).attribute(37).add<uint8_t>(50).end().data()));
	EXPECT_FALSE(load(Bytes(attributes).attribute(37).add<uint8_t>(51).end().data())) << "shield reduction out of range";
}

TEST(ConditionSerializationTest, RequiresTheHeaderOrder) {
	Bytes swapped;
	swapped.attribute(2).add<int32_t>(0);
	swapped.attribute(1).add<uint8_t>(12);
	EXPECT_FALSE(load(swapped.data()));
}

TEST(ConditionSerializationTest, KeepsAbsorbsIncreasesAndBuffs) {
	// These values are calculated when the condition starts, so the stored bytes are the way to set all of them.
	auto stored = attributesBytes({ .type = 20, .ticks = 10000 }, {}, { 0, 0, 0, 0, 50 }, { 1, 2, 3, 4, 5, 6, 7 }, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 }, { -1, -2, -3, -4, -5, -6, -7, -8, -9, -10, -11, -12, -13, -14 }, 0, 0);
	const auto expected = hex(stored.data());
	const auto loaded = load(stored.end().data());
	ASSERT_TRUE(loaded);
	EXPECT_EQ(expected, hex(save(loaded)));
}

TEST(ConditionSerializationTest, SkipsAbsorbsAndIncreasesWithAnUnknownIndex) {
	for (const uint8_t attribute : { 32, 33 }) {
		SCOPED_TRACE(attribute);
		auto stored = header({ .type = 20, .ticks = 10000 });
		stored.attribute(attribute);
		stored.add<uint8_t>(14).add<int32_t>(99);
		stored.add<uint8_t>(255).add<int32_t>(99);
		for (uint8_t i = 2; i < 14; ++i) {
			stored.add(i).add<int32_t>(i);
		}

		std::array<int32_t, 14> values {};
		for (int32_t i = 2; i < 14; ++i) {
			values[i] = i;
		}
		const std::array<int32_t, 14> none {};
		const auto isAbsorb = attribute == 32;
		const auto expected = attributesBytes({ .type = 20, .ticks = 10000 }, {}, {}, {}, isAbsorb ? values : none, isAbsorb ? none : values, 0, 0);

		const auto loaded = load(stored.end().data());
		ASSERT_TRUE(loaded);
		EXPECT_EQ(hex(expected.data()), hex(save(loaded)));
	}
}

TEST(ConditionSerializationTest, SkipsMoreAttributesThanExpected) {
	constexpr Header values { .type = 20, .ticks = 10000 };
	constexpr uint8_t skill = 22;
	constexpr uint8_t stat = 23;
	constexpr uint8_t buff = 24;
	const auto expectLoaded = [](const Bytes &expected, Bytes stored) {
		const auto loaded = load(stored.end().data());
		ASSERT_TRUE(loaded);
		EXPECT_EQ(hex(expected.data()), hex(save(loaded)));
	};
	const auto repeat = [](Bytes &bytes, uint8_t attribute, size_t count, int32_t value) {
		for (size_t i = 0; i < count; ++i) {
			bytes.attribute(attribute).add(value);
		}
	};

	std::array<int32_t, 13> skills {};
	skills.fill(7);
	auto stored = header(values);
	repeat(stored, skill, skills.size(), 7);
	repeat(stored, skill, 14, 99);
	expectLoaded(attributesBytes(values, skills, {}, {}, {}, {}, 0, 0), stored);

	std::array<int32_t, 5> stats {};
	stats.fill(7);
	stored = header(values);
	repeat(stored, stat, stats.size(), 7);
	repeat(stored, stat, 13, 99);
	expectLoaded(attributesBytes(values, {}, stats, {}, {}, {}, 0, 0), stored);

	// The skill saved after the extra buff keeps its place.
	std::array<int32_t, 7> buffs {};
	buffs.fill(7);
	stored = header(values);
	repeat(stored, buff, buffs.size(), 7);
	repeat(stored, buff, 1, 5);
	repeat(stored, skill, 1, 8);
	expectLoaded(attributesBytes(values, { 8 }, {}, buffs, {}, {}, 0, 0), stored);
}

TEST(ConditionSerializationTest, KeepsTheOutfit) {
	const auto condition = Condition::create(CONDITION_OUTFIT, { .source = CONDITIONID_COMBAT, .duration = 30000 });
	Outfit_t outfit;
	outfit.lookType = 128;
	outfit.lookTypeEx = 2;
	outfit.lookMount = 3;
	outfit.lookHead = 4;
	outfit.lookBody = 5;
	outfit.lookLegs = 6;
	outfit.lookFeet = 7;
	outfit.lookAddons = 8;
	outfit.lookMountHead = 9;
	outfit.lookMountBody = 10;
	outfit.lookMountLegs = 11;
	outfit.lookMountFeet = 12;
	outfit.lookFamiliarsType = 13;
	outfit.lookWing = 14;
	outfit.lookAura = 15;
	outfit.lookEffect = 16;
	outfit.lookShader = 17;
	condition->setLook(outfit);

	auto expected = header({ .type = 7, .ticks = 30000 });
	expected.attribute(25);
	const auto outfitStart = expected.data().size();
	expected.add<uint16_t>(128).add<uint16_t>(2).add<uint16_t>(3);
	for (uint8_t value = 4; value <= 12; ++value) {
		expected.add(value);
	}
	// The structure has one padding byte here. Its value is not defined, so it is not compared.
	const auto padding = outfitStart + 15;
	expected.add<uint8_t>(0);
	for (uint16_t value = 13; value <= 17; ++value) {
		expected.add(value);
	}

	auto saved = save(condition);
	ASSERT_EQ(expected.data().size(), saved.size());
	saved[padding] = 0;
	EXPECT_EQ(hex(expected.data()), hex(saved));

	const auto loaded = load(expected.end().data());
	ASSERT_TRUE(loaded);
	auto reloaded = save(loaded);
	reloaded[padding] = 0;
	EXPECT_EQ(hex(saved), hex(reloaded));
	EXPECT_FALSE(load(expected.data().substr(0, padding)));
}

TEST(ConditionSerializationTest, CloneWritesTheSameBytesAndIsIndependent) {
	for (const auto &sample : samples()) {
		SCOPED_TRACE(sample.name);
		const auto before = hex(save(sample.condition));
		const auto clone = sample.condition->clone();
		ASSERT_TRUE(clone);
		ASSERT_NE(sample.condition, clone);
		const Condition &original = *sample.condition;
		const Condition &copy = *clone;
		EXPECT_EQ(original.getType(), copy.getType());
		EXPECT_EQ(original.getEndTime(), copy.getEndTime());
		EXPECT_EQ(original.getIcons(), copy.getIcons());
		EXPECT_EQ(before, hex(save(clone)));

		clone->setDuration(1);
		clone->setParameter(CONDITION_PARAM_SUBID, 999);
		clone->addDamage(1, 2000, -1);
		EXPECT_NE(before, hex(save(clone)));
		EXPECT_EQ(before, hex(save(sample.condition)));
	}
}
