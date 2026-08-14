#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/message/networkmessage.hpp"
#include "server/network/protocol/login_world_profile_payload.hpp"
#include "server/network/protocol/protocol_profile.hpp"

namespace {
	constexpr uint8_t SENTINEL = 0xEE;

	struct SerializedLogin {
		std::vector<uint8_t> bytes;
		LoginWorldProfilePayload::Result result;
	};

	LoginWorldProfilePayload::Context makeContext(const ProtocolProfile* profile) {
		return {
			.profile = profile,
			.playerId = 0x12345678,
			.serverBeat = 0x0032,
			.speedA = 0,
			.speedB = 0,
			.speedC = 0,
			.inlineBugReportAllowed = true,
			.expertPvpEnabled = false,
			.storeImagesUrl = "x",
			.coinPackageSize = 0x7A,
			.worldType = WORLD_TYPE_PVP,
		};
	}

	SerializedLogin serialize(LoginWorldProfilePayload::Context context) {
		NetworkMessage msg;
		const auto result = LoginWorldProfilePayload::writeLoginSuccess(msg, context);
		msg.addByte(SENTINEL);

		const auto* first = msg.getBuffer() + NetworkMessage::INITIAL_BUFFER_POSITION;
		return {
			.bytes = std::vector<uint8_t>(first, first + msg.getLength()),
			.result = result,
		};
	}

	std::vector<uint8_t> currentPrefix(bool expertPvpEnabled) {
		return {
			0x17,
			0x78,
			0x56,
			0x34,
			0x12,
			0x32,
			0x00,
			0x03,
			0xFF,
			0xFF,
			0xFF,
			0x7F,
			0x03,
			0xFF,
			0xFF,
			0xFF,
			0x7F,
			0x03,
			0xFF,
			0xFF,
			0xFF,
			0x7F,
			expertPvpEnabled ? uint8_t { 0x01 } : uint8_t { 0x00 },
			expertPvpEnabled ? uint8_t { 0x01 } : uint8_t { 0x00 },
			0x01,
			0x00,
			0x78,
		};
	}

	std::vector<uint8_t> tibia1100Prefix(bool inlineBugReportAllowed, bool expertPvpEnabled) {
		auto bytes = currentPrefix(expertPvpEnabled);
		bytes.insert(bytes.begin() + 22, inlineBugReportAllowed ? 0x01 : 0x00);
		return bytes;
	}
}

TEST(LoginWorldProfilePayloadTest, WritesEveryCurrentWorldTypeAtTheExactLoginBoundary) {
	const auto &current = ProtocolProfileRegistry::getCurrentProfile();
	struct WorldFixture {
		WorldType_t worldType;
		bool expertPvpEnabled;
		uint8_t clientWorldType;
		bool sendsExivaRestrictions;
	};
	const std::array fixtures {
		WorldFixture { WORLD_TYPE_PVP, false, 0x00, false },
		WorldFixture { WORLD_TYPE_NO_PVP, false, 0x01, true },
		WorldFixture { WORLD_TYPE_PVP_ENFORCED, false, 0x02, false },
		// Expert PvP deliberately reuses the proven Open PvP client value.
		WorldFixture { WORLD_TYPE_PVP, true, 0x00, false },
	};

	for (const auto &fixture : fixtures) {
		auto context = makeContext(&current);
		context.worldType = fixture.worldType;
		context.expertPvpEnabled = fixture.expertPvpEnabled;

		const auto serialized = serialize(context);
		// The current profile does not expose the Expert PvP controls.
		auto expected = currentPrefix(false);
		expected.insert(expected.end(), { 0x7A, 0x00, fixture.clientWorldType, SENTINEL });

		EXPECT_EQ(serialized.bytes, expected);
		EXPECT_TRUE(serialized.result.usesModernWorldProfile);
		EXPECT_EQ(serialized.result.sendExivaRestrictions, fixture.sendsExivaRestrictions);
	}
}

TEST(LoginWorldProfilePayloadTest, PreservesTheTibia1100LoginTailByteForByte) {
	const auto* tibia1100 = ProtocolProfileRegistry::getProfile(ProtocolProfileId::Tibia1100);
	ASSERT_NE(tibia1100, nullptr);

	auto context = makeContext(tibia1100);
	context.coinPackageSize = 0x1234;
	context.expertPvpEnabled = true;
	const auto serialized = serialize(context);

	auto expected = tibia1100Prefix(true, true);
	expected.insert(expected.end(), { 0x34, 0x12, SENTINEL });
	EXPECT_EQ(serialized.bytes, expected);
	EXPECT_FALSE(serialized.result.usesModernWorldProfile);
	EXPECT_FALSE(serialized.result.sendExivaRestrictions);
}

TEST(LoginWorldProfilePayloadTest, PreservesEveryCipsoft860AndOtcV8LoginBoundary) {
	const std::array profileIds {
		ProtocolProfileId::Cipsoft860Vanilla,
		ProtocolProfileId::Cipsoft860ExtendedAssets,
		ProtocolProfileId::Cipsoft860CanaryExtended,
		ProtocolProfileId::OTCv8Extended860,
	};
	const std::vector<uint8_t> expected {
		0x0A,
		0x78,
		0x56,
		0x34,
		0x12,
		0x32,
		0x00,
		0x01,
		SENTINEL,
	};

	for (const auto profileId : profileIds) {
		const auto* profile = ProtocolProfileRegistry::getProfile(profileId);
		ASSERT_NE(profile, nullptr);
		auto context = makeContext(profile);
		if (profileId == ProtocolProfileId::OTCv8Extended860) {
			context.isOtc = true;
			context.otcV8Version = 260;
		}
		const auto serialized = serialize(context);

		EXPECT_EQ(serialized.bytes, expected) << static_cast<int>(profileId);
		EXPECT_FALSE(serialized.result.usesModernWorldProfile);
		EXPECT_FALSE(serialized.result.sendExivaRestrictions);
	}
}

TEST(LoginWorldProfilePayloadTest, KeepsCurrentOtcAndOtcV8OnTheirLegacyTail) {
	const auto &current = ProtocolProfileRegistry::getCurrentProfile();
	struct OtcFixture {
		bool isOtc;
		uint16_t otcV8Version;
	};
	const std::array fixtures {
		OtcFixture { true, 0 },
		OtcFixture { false, 260 },
		OtcFixture { true, 260 },
	};

	for (const auto &fixture : fixtures) {
		auto context = makeContext(&current);
		context.coinPackageSize = 0x1234;
		context.worldType = WORLD_TYPE_NO_PVP;
		context.isOtc = fixture.isOtc;
		context.otcV8Version = fixture.otcV8Version;

		const auto serialized = serialize(context);
		auto expected = currentPrefix(false);
		expected.insert(expected.end(), { 0x34, 0x12, 0x01, SENTINEL });

		EXPECT_EQ(serialized.bytes, expected);
		EXPECT_FALSE(serialized.result.usesModernWorldProfile);
		EXPECT_TRUE(serialized.result.sendExivaRestrictions);
	}
}

TEST(LoginWorldProfilePayloadTest, SaturatesModernAndLegacyCoinPackageWidths) {
	const auto &current = ProtocolProfileRegistry::getCurrentProfile();
	const auto* tibia1100 = ProtocolProfileRegistry::getProfile(ProtocolProfileId::Tibia1100);
	ASSERT_NE(tibia1100, nullptr);

	for (const auto &[configured, expectedCoin] : std::array<std::pair<int32_t, uint8_t>, 2> {
			 std::pair { -1, uint8_t { 0x00 } },
			 std::pair { 256, uint8_t { 0xFF } },
		 }) {
		auto context = makeContext(&current);
		context.coinPackageSize = configured;
		const auto serialized = serialize(context);
		auto expected = currentPrefix(false);
		expected.insert(expected.end(), { expectedCoin, 0x00, 0x00, SENTINEL });
		EXPECT_EQ(serialized.bytes, expected);
	}

	struct LegacyCoinFixture {
		int32_t configured;
		uint8_t expectedLow;
		uint8_t expectedHigh;
	};
	for (const auto &[configured, expectedLow, expectedHigh] : std::array {
			 LegacyCoinFixture { -1, 0x00, 0x00 },
			 LegacyCoinFixture { 70000, 0xFF, 0xFF },
		 }) {
		auto context = makeContext(tibia1100);
		context.coinPackageSize = configured;
		context.inlineBugReportAllowed = false;
		const auto serialized = serialize(context);
		auto expected = tibia1100Prefix(false, false);
		expected.insert(expected.end(), { expectedLow, expectedHigh, SENTINEL });
		EXPECT_EQ(serialized.bytes, expected);
	}

	auto otcContext = makeContext(&current);
	otcContext.isOtc = true;
	otcContext.coinPackageSize = 70000;
	const auto otcSerialized = serialize(otcContext);
	auto otcExpected = currentPrefix(false);
	otcExpected.insert(otcExpected.end(), { 0xFF, 0xFF, 0x00, SENTINEL });
	EXPECT_EQ(otcSerialized.bytes, otcExpected);
}

TEST(LoginWorldProfilePayloadTest, GatesTheModernWorldProfileToCurrentOnly) {
	const auto &current = ProtocolProfileRegistry::getCurrentProfile();
	EXPECT_TRUE(current.hasFeature(ProtocolFeature::ModernLoginWorldProfile));

	for (const auto profileId : {
			 ProtocolProfileId::Tibia1100,
			 ProtocolProfileId::Cipsoft860Vanilla,
			 ProtocolProfileId::Cipsoft860ExtendedAssets,
			 ProtocolProfileId::Cipsoft860CanaryExtended,
			 ProtocolProfileId::OTCv8Extended860,
		 }) {
		const auto* profile = ProtocolProfileRegistry::getProfile(profileId);
		ASSERT_NE(profile, nullptr);
		EXPECT_FALSE(profile->hasFeature(ProtocolFeature::ModernLoginWorldProfile));
	}
}
