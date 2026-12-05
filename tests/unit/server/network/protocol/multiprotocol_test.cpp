/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "server/network/protocol/protocol.hpp"
#include "server/network/protocol/protocol_profile.hpp"
#include "server/network/protocol/protocol_session_hint.hpp"
#include "server/network/protocol/transport_codec.hpp"
#include "server/network/message/networkmessage.hpp"
#include "server/network/message/outputmessage.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstddef>
	#include <cstring>
	#include <memory>
	#include <vector>
	#include <zlib.h>
#endif

namespace {
	class CurrentTransportProtocol final : public Protocol {
	public:
		explicit CurrentTransportProtocol(const std::array<uint32_t, 4> &xteaKey) :
			Protocol(nullptr) {
			setXTEAKey(xteaKey.data());
			setChecksumMethod(CHECKSUM_METHOD_SEQUENCE);
			enableXTEAEncryption();
		}

		void onRecvFirstMessage(NetworkMessage &) override { }
	};

	[[nodiscard]] uint16_t readU16(const std::byte* buffer) {
		return static_cast<uint16_t>(std::to_integer<uint8_t>(buffer[0])) | static_cast<uint16_t>(std::to_integer<uint8_t>(buffer[1]) << 8);
	}

	// High-entropy bytes do not deflate, so the codec must keep them uncompressed even when compression is configured.
	// The bytes are a fixed hash of their position (SplitMix64 finalizer), so every run sends the same frames; this is
	// test data only and is never used where unpredictability matters.
	[[nodiscard]] std::vector<char> makeIncompressiblePayload(size_t length) {
		std::vector<char> payload(length);
		uint64_t word = 0;
		for (size_t index = 0; index < length; ++index) {
			const size_t byteInWord = index % sizeof(uint64_t);
			if (byteInWord == 0) {
				uint64_t mixed = (index / sizeof(uint64_t) + 1) * 0x9E3779B97F4A7C15ULL;
				mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9ULL;
				mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBULL;
				word = mixed ^ (mixed >> 31);
			}
			payload[index] = static_cast<char>(static_cast<uint8_t>(word >> (8 * byteInWord)));
		}
		return payload;
	}

	[[nodiscard]] uint32_t readU32(const std::byte* buffer) {
		return static_cast<uint32_t>(std::to_integer<uint8_t>(buffer[0])) | (static_cast<uint32_t>(std::to_integer<uint8_t>(buffer[1])) << 8) | (static_cast<uint32_t>(std::to_integer<uint8_t>(buffer[2])) << 16) | (static_cast<uint32_t>(std::to_integer<uint8_t>(buffer[3])) << 24);
	}
}

TEST(ProtocolProfileRegistryTest, Version860ProfilesAreDifferentProfiles) {
	using enum ProtocolProfileId;
	const auto* vanilla = ProtocolProfileRegistry::resolveByClientVersion(860, ClientWireFamily::CipsoftVanilla);
	const auto* shippedExtendedAssets = ProtocolProfileRegistry::resolveByClientVersionAndAssets(
		860,
		ClientAssetSignatures {
			.dat = 0x4C2C7993,
			.spr = 0x4C220594,
			.pic = 0x4AE5C3D3,
		},
		ClientWireFamily::CipsoftVanilla
	);
	const auto* canaryAssets = ProtocolProfileRegistry::resolveByClientVersionAndAssets(
		860,
		ClientAssetSignatures {
			.dat = 0x44363843,
			.spr = 0x53363843,
			.pic = 0x50363843,
		},
		ClientWireFamily::CipsoftVanilla
	);
	const auto* extendedAssets = ProtocolProfileRegistry::getProfile(Cipsoft860ExtendedAssets);
	const auto* otcv8 = ProtocolProfileRegistry::resolveByClientVersion(860, ClientWireFamily::OTCv8Extended);

	ASSERT_NE(nullptr, vanilla);
	ASSERT_NE(nullptr, shippedExtendedAssets);
	ASSERT_NE(nullptr, canaryAssets);
	ASSERT_NE(nullptr, extendedAssets);
	ASSERT_NE(nullptr, otcv8);
	EXPECT_NE(vanilla->id, otcv8->id);
	EXPECT_NE(vanilla->id, extendedAssets->id);
	EXPECT_NE(extendedAssets->id, otcv8->id);
	EXPECT_EQ(Cipsoft860Vanilla, vanilla->id);
	EXPECT_EQ(Cipsoft860CanaryExtended, shippedExtendedAssets->id);
	EXPECT_EQ(Cipsoft860CanaryExtended, canaryAssets->id);
	EXPECT_EQ(Cipsoft860ExtendedAssets, extendedAssets->id);
	EXPECT_EQ(OTCv8Extended860, otcv8->id);
	EXPECT_EQ(ClientWireFamily::CipsoftVanilla, vanilla->wireFamily);
	EXPECT_EQ(ClientWireFamily::CipsoftVanilla, shippedExtendedAssets->wireFamily);
	EXPECT_EQ(ClientWireFamily::CipsoftVanilla, extendedAssets->wireFamily);
	EXPECT_EQ(ClientWireFamily::OTCv8Extended, otcv8->wireFamily);
	EXPECT_EQ(RSAKeyFamily::OpenTibia, vanilla->rsaKeyFamily);
	EXPECT_EQ(860, vanilla->clientVersion);
	EXPECT_EQ(860, shippedExtendedAssets->clientVersion);
	EXPECT_EQ(860, extendedAssets->clientVersion);
	EXPECT_EQ(860, otcv8->clientVersion);
	EXPECT_TRUE(vanilla->hasFeature(ProtocolFeature::InlineLoginBugReportFlag));
	EXPECT_TRUE(vanilla->hasFeature(ProtocolFeature::RequiresItemMapper));
	EXPECT_FALSE(vanilla->hasFeature(ProtocolFeature::ExpertPvpModeByte));
	EXPECT_TRUE(shippedExtendedAssets->hasFeature(ProtocolFeature::ExtendedSpriteFiles));
	EXPECT_TRUE(shippedExtendedAssets->hasFeature(ProtocolFeature::MagicEffectU16));
	EXPECT_FALSE(shippedExtendedAssets->hasFeature(ProtocolFeature::RequiresItemMapper));
	EXPECT_FALSE(shippedExtendedAssets->hasFeature(ProtocolFeature::ExpertPvpModeByte));
	EXPECT_TRUE(extendedAssets->hasFeature(ProtocolFeature::InlineLoginBugReportFlag));
	EXPECT_TRUE(extendedAssets->hasFeature(ProtocolFeature::ExtendedSpriteFiles));
	EXPECT_FALSE(extendedAssets->hasFeature(ProtocolFeature::MagicEffectU16));
	EXPECT_FALSE(extendedAssets->hasFeature(ProtocolFeature::RequiresItemMapper));
	EXPECT_FALSE(extendedAssets->hasFeature(ProtocolFeature::ExpertPvpModeByte));
	EXPECT_TRUE(otcv8->hasFeature(ProtocolFeature::InlineLoginBugReportFlag));
	EXPECT_FALSE(otcv8->hasFeature(ProtocolFeature::ExpertPvpModeByte));
	EXPECT_TRUE(ProtocolProfileRegistry::isProfileAllowed(vanilla->id));
	EXPECT_TRUE(ProtocolProfileRegistry::isProfileAllowed(shippedExtendedAssets->id));
	EXPECT_TRUE(ProtocolProfileRegistry::isProfileAllowed(extendedAssets->id));
	EXPECT_FALSE(ProtocolProfileRegistry::isProfileAllowed(otcv8->id));
}

TEST(ProtocolProfileRegistryTest, Cipsoft860UsesClassicLoginLayouts) {
	const auto* accountLayout = ProtocolProfileRegistry::resolveAccountLoginLayout(860);
	const auto* gameLayout = ProtocolProfileRegistry::resolveGameLoginLayout(860);
	const auto* profile = ProtocolProfileRegistry::getProfile(ProtocolProfileId::Cipsoft860Vanilla);

	ASSERT_NE(nullptr, accountLayout);
	ASSERT_NE(nullptr, gameLayout);
	ASSERT_NE(nullptr, profile);
	EXPECT_EQ(TransportProfileId::LegacyClassic, accountLayout->responseTransport);
	EXPECT_EQ(12, accountLayout->bytesToSkipBeforeRsa);
	EXPECT_TRUE(accountLayout->hasAssetSignaturesBeforeRsa);
	EXPECT_EQ(AccountCharacterListLayout::LegacyCharacterList, accountLayout->characterListLayout);
	EXPECT_FALSE(accountLayout->sendsSessionKey);
	EXPECT_FALSE(gameLayout->hasClientVersionU32);
	EXPECT_FALSE(gameLayout->hasContentRevisionU16);
	EXPECT_FALSE(gameLayout->hasPreviewState);
	EXPECT_EQ(GameLoginAuthenticationLayout::AccountPassword, gameLayout->authenticationLayout);
	EXPECT_EQ(TransportProfileId::LegacyClassic, profile->initialBehavior.transport);
	EXPECT_EQ(ChallengeLayout::Cipsoft860LoginChallenge, profile->initialBehavior.challenge.layout);

	const auto* extendedProfile = ProtocolProfileRegistry::getProfile(ProtocolProfileId::Cipsoft860ExtendedAssets);
	const auto* extendedAccountLayout = ProtocolProfileRegistry::resolveAccountLoginLayout(ProtocolProfileId::Cipsoft860ExtendedAssets);
	const auto* extendedGameLayout = ProtocolProfileRegistry::resolveGameLoginLayout(ProtocolProfileId::Cipsoft860ExtendedAssets);
	const auto* canaryProfile = ProtocolProfileRegistry::getProfile(ProtocolProfileId::Cipsoft860CanaryExtended);
	const auto* canaryAccountLayout = ProtocolProfileRegistry::resolveAccountLoginLayout(ProtocolProfileId::Cipsoft860CanaryExtended);
	const auto* canaryGameLayout = ProtocolProfileRegistry::resolveGameLoginLayout(ProtocolProfileId::Cipsoft860CanaryExtended);
	ASSERT_NE(nullptr, extendedProfile);
	ASSERT_NE(nullptr, extendedAccountLayout);
	ASSERT_NE(nullptr, extendedGameLayout);
	ASSERT_NE(nullptr, canaryProfile);
	ASSERT_NE(nullptr, canaryAccountLayout);
	ASSERT_NE(nullptr, canaryGameLayout);
	EXPECT_TRUE(profile->initialBehavior.hasSameWireBehavior(extendedProfile->initialBehavior));
	EXPECT_TRUE(profile->initialBehavior.hasSameWireBehavior(canaryProfile->initialBehavior));
	EXPECT_EQ(AccountCharacterListLayout::LegacyCharacterList, extendedAccountLayout->characterListLayout);
	EXPECT_EQ(AccountCharacterListLayout::LegacyCharacterList, canaryAccountLayout->characterListLayout);
	EXPECT_EQ(GameLoginAuthenticationLayout::AccountPassword, extendedGameLayout->authenticationLayout);
	EXPECT_EQ(GameLoginAuthenticationLayout::AccountPassword, canaryGameLayout->authenticationLayout);
}

TEST(ProtocolProfileRegistryTest, CurrentAnd1100UseDifferentInitialWireBehavior) {
	const auto &current = ProtocolProfileRegistry::getCurrentProfile();
	const auto* tibia1100 = ProtocolProfileRegistry::getProfile(ProtocolProfileId::Tibia1100);

	ASSERT_NE(nullptr, tibia1100);
	EXPECT_NE(current.id, tibia1100->id);
	EXPECT_FALSE(current.initialBehavior.hasSameWireBehavior(tibia1100->initialBehavior));
	EXPECT_FALSE(current.hasFeature(ProtocolFeature::ExpertPvpModeByte));
	EXPECT_TRUE(tibia1100->hasFeature(ProtocolFeature::ExpertPvpModeByte));
	EXPECT_TRUE(current.hasFeature(ProtocolFeature::TacticsWithoutFightMode));
	EXPECT_TRUE(tibia1100->hasFeature(ProtocolFeature::OldProtocolCompat));
	EXPECT_FALSE(tibia1100->hasFeature(ProtocolFeature::TacticsWithoutFightMode));
	EXPECT_TRUE(ProtocolProfileRegistry::isProfileAllowed(tibia1100->id));
}

TEST(ConnectionTransportTest, ProtocolGameNoLongerImpliesModernFraming) {
	const auto modernSize = TransportCodecs::currentModern().decodeBodySize(1);
	const auto rawSize = TransportCodecs::rawClientFirst().decodeBodySize(1);
	const auto legacySize = TransportCodecs::legacyClassic().decodeBodySize(1);

	ASSERT_TRUE(modernSize);
	ASSERT_TRUE(rawSize);
	ASSERT_TRUE(legacySize);
	EXPECT_EQ(XTEA_MULTIPLE + CHECKSUM_LENGTH, *modernSize);
	EXPECT_EQ(1, *rawSize);
	EXPECT_EQ(1, *legacySize);
	EXPECT_EQ(CHECKSUM_LENGTH + 2, TransportCodecs::currentModern().getProfile().serverFirstPacketHeaderBytes);
	EXPECT_EQ(CHECKSUM_LENGTH + 1, TransportCodecs::legacyClassic().getProfile().serverFirstPacketHeaderBytes);
}

TEST(ConnectionTransportTest, LegacyEncryptedOutboundHeaderFitsInitialBuffer) {
	constexpr auto legacyEncryptedHeaderSize = HEADER_LENGTH + CHECKSUM_LENGTH + sizeof(uint16_t);
	EXPECT_GE(NetworkMessage::INITIAL_BUFFER_POSITION, legacyEncryptedHeaderSize);
}

TEST(ConnectionTransportTest, CurrentEncryptedPayloadExcludesPaddingHeader) {
	constexpr std::array<uint32_t, 4> xteaKey {
		0x10203040,
		0x11223344,
		0x55667788,
		0x90ABCDEF,
	};
	CurrentTransportProtocol sender(xteaKey);
	CurrentTransportProtocol receiver(xteaKey);
	OutputMessage outgoing;
	outgoing.addByte(0x5F);
	outgoing.addByte(0x01);

	const auto &codec = TransportCodecs::currentModern();
	codec.encodeOutbound(sender, outgoing);

	NetworkMessage incoming;
	std::memcpy(incoming.getBuffer(), outgoing.getOutputBuffer(), outgoing.getLength());
	incoming.setLength(outgoing.getLength());
	incoming.setBufferPosition(HEADER_LENGTH);
	ASSERT_TRUE(codec.prepareInbound(receiver, incoming));

	EXPECT_EQ(0x5F, incoming.getByte());
	EXPECT_EQ(1, incoming.getUnreadBytes());
	EXPECT_EQ(0x01, incoming.getByte());
	EXPECT_EQ(0, incoming.getUnreadBytes());
	EXPECT_FALSE(incoming.canRead(1));
}

TEST(ConnectionTransportTest, LegacyLoginChallengeIncludesInnerMessageSize) {
	OutputMessage msg;
	constexpr uint32_t timestamp = 0x01020304;
	constexpr uint8_t random = 0x7A;

	msg.addByte(0x1F);
	msg.add<uint32_t>(timestamp);
	msg.addByte(random);
	msg.writeLegacyInnerLength();
	const uint32_t checksum = adlerChecksum(msg.getOutputBuffer(), msg.getLength());
	msg.writeChecksum(checksum);
	msg.writeRawMessageLength();

	const uint8_t* buffer = msg.getOutputBuffer();
	const auto* byteBuffer = reinterpret_cast<const std::byte*>(buffer);
	constexpr uint16_t payloadSize = 1 + sizeof(uint32_t) + sizeof(uint8_t);
	constexpr uint16_t bodySize = CHECKSUM_LENGTH + sizeof(uint16_t) + payloadSize;

	EXPECT_EQ(HEADER_LENGTH + bodySize, msg.getLength());
	EXPECT_EQ(bodySize, readU16(byteBuffer));
	EXPECT_EQ(checksum, readU32(byteBuffer + HEADER_LENGTH));
	EXPECT_EQ(payloadSize, readU16(byteBuffer + HEADER_LENGTH + CHECKSUM_LENGTH));
	EXPECT_EQ(0x1F, buffer[HEADER_LENGTH + CHECKSUM_LENGTH + sizeof(uint16_t)]);
	EXPECT_EQ(random, buffer[HEADER_LENGTH + CHECKSUM_LENGTH + sizeof(uint16_t) + 1 + sizeof(uint32_t)]);
}

TEST(SessionHintTest, ClaimDoesNotConsumeHint) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000101;
	const std::string session = "account-one\npassword-one";
	const std::string character = "Hint Knight";

	store.registerHint(testIp, ProtocolProfileId::Tibia1100, session, { character });

	const auto lease = store.claimByIp(testIp);
	ASSERT_TRUE(lease);
	EXPECT_TRUE(store.consumeIfMatches(*lease, session, character, 1100));
}

TEST(SessionHintTest, ModernHintIsConsumedAfterValidatedLogin) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000107;
	const std::string session = "modern-relog\npassword";
	const std::string character = "Modern Relog";

	store.registerHint(testIp, ProtocolProfileId::Current, session, { character });

	const auto lease = store.claimByIp(testIp);
	ASSERT_TRUE(lease);
	EXPECT_TRUE(store.consumeIfMatches(*lease, session, character, CLIENT_VERSION));
	EXPECT_FALSE(store.claimByIp(testIp));
}

TEST(SessionHintTest, LegacyHintRemainsClaimableAfterValidatedRelog) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000108;
	const std::string session = "legacy-relog\npassword";
	const std::string character = "Legacy Relog";

	store.registerHint(testIp, ProtocolProfileId::Cipsoft860CanaryExtended, session, { character });

	const auto firstLease = store.claimByIp(testIp);
	ASSERT_TRUE(firstLease);
	EXPECT_EQ(TransportProfileId::LegacyClassic, firstLease->behavior.transport);
	EXPECT_TRUE(store.consumeIfMatches(*firstLease, session, character, 860));

	const auto relogLease = store.claimByIp(testIp);
	ASSERT_TRUE(relogLease);
	EXPECT_EQ(TransportProfileId::LegacyClassic, relogLease->behavior.transport);
	EXPECT_TRUE(store.consumeIfMatches(*relogLease, session, character, 860));
}

TEST(SessionHintTest, SameInitialBehaviorDifferentProfilesCanSelectTransport) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000102;
	const std::string vanillaSession = "vanilla-account\nvanilla-password";
	const std::string extendedSession = "extended-account\nextended-password";

	store.registerHint(testIp, ProtocolProfileId::Cipsoft860Vanilla, vanillaSession, { "Vanilla Character" });
	store.registerHint(testIp, ProtocolProfileId::Cipsoft860CanaryExtended, extendedSession, { "Extended Character" });

	const auto lease = store.claimByIp(testIp);
	ASSERT_TRUE(lease);
	EXPECT_EQ(2, lease->candidateIds.size());
	EXPECT_TRUE(store.consumeIfMatches(*lease, extendedSession, "Extended Character", 860));
}

TEST(SessionHintTest, ConflictingCurrentAnd1100HintsDoNotSelectTransport) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000103;

	store.registerHint(testIp, ProtocolProfileId::Current, "modern-account\nmodern-password", { "Modern Character" });
	store.registerHint(testIp, ProtocolProfileId::Tibia1100, "old-account\nold-password", { "Old Character" });

	const auto lease = store.claimByIp(testIp);
	EXPECT_FALSE(lease);
}

TEST(SessionHintTest, Conflicting860AndModernHintsDoNotSelectLegacy) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000104;

	store.registerHint(testIp, ProtocolProfileId::Current, "modern-account\nmodern-password", { "Modern Character" });
	store.registerHint(testIp, ProtocolProfileId::Cipsoft860Vanilla, "legacy-account\nlegacy-password", { "Legacy Character" });

	const auto lease = store.claimByIp(testIp);
	EXPECT_FALSE(lease);
}

TEST(SessionHintTest, NewHintReplacesOlderSameIpCharacterHint) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000105;
	const std::string character = "Shared Character";
	const std::string modernSession = "modern-account\nmodern-password";
	const std::string legacySession = "legacy-account\nlegacy-password";

	store.registerHint(testIp, ProtocolProfileId::Current, modernSession, { character });
	store.registerHint(testIp, ProtocolProfileId::Cipsoft860Vanilla, legacySession, { character });

	const auto lease = store.claimByIp(testIp);
	ASSERT_TRUE(lease);
	EXPECT_EQ(TransportProfileId::LegacyClassic, lease->behavior.transport);
	EXPECT_TRUE(store.consumeIfMatches(*lease, legacySession, character, 860));
}

TEST(SessionHintTest, WrongCharacterDoesNotConsumeHint) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000109;
	const std::string session = "account-two\npassword-two";
	const std::string character = "Correct Character";

	store.registerHint(testIp, ProtocolProfileId::Tibia1100, session, { character });

	const auto lease = store.claimByIp(testIp);
	ASSERT_TRUE(lease);
	EXPECT_FALSE(store.consumeIfMatches(*lease, session, "Wrong Character", 1100));
	EXPECT_TRUE(store.consumeIfMatches(*lease, session, character, 1100));
}

TEST(SessionHintTest, ConsumeReturnsMatchedAssetProfile) {
	auto &store = ProtocolSessionHintStore::getInstance();
	constexpr uint32_t testIp = 0x0A000106;
	const std::string session = "extended-account\nextended-password";
	const std::string character = "Extended Character";

	store.registerHint(testIp, ProtocolProfileId::Cipsoft860CanaryExtended, session, { character });

	const auto lease = store.claimByIp(testIp);
	ASSERT_TRUE(lease);
	const auto matchedProfile = store.consumeAndResolveProfile(*lease, session, character, 860);
	ASSERT_TRUE(matchedProfile);
	EXPECT_EQ(ProtocolProfileId::Cipsoft860CanaryExtended, *matchedProfile);
}

TEST(ConnectionTransportTest, MaximumProtocolFramesRemainEncodableForEncryptedLayouts) {
	constexpr std::array<uint32_t, 4> xteaKey {
		0x0BADF00D,
		0x13579BDF,
		0x2468ACE0,
		0xDEADBEEF,
	};
	for (const auto* codec : { &TransportCodecs::currentModern(), &TransportCodecs::legacyClassic() }) {
		for (size_t length = MAX_PROTOCOL_BODY_LENGTH - XTEA_MULTIPLE; length <= MAX_PROTOCOL_BODY_LENGTH; ++length) {
			SCOPED_TRACE(::testing::Message() << "codec=" << static_cast<const void*>(codec) << " payload=" << length);
			CurrentTransportProtocol sender(xteaKey);
			CurrentTransportProtocol receiver(xteaKey);
			const auto payload = makeIncompressiblePayload(length);

			const auto outgoing = std::make_unique<OutputMessage>();
			outgoing->addBytes(payload.data(), payload.size());
			ASSERT_EQ(length, outgoing->getLength());
			codec->encodeOutbound(sender, *outgoing);

			const size_t frameLength = outgoing->getLength();
			ASSERT_LE(frameLength, static_cast<size_t>(NETWORKMESSAGE_MAXSIZE));
			EXPECT_EQ(0, (frameLength - HEADER_LENGTH - CHECKSUM_LENGTH) % XTEA_MULTIPLE);

			const auto incoming = std::make_unique<NetworkMessage>();
			std::memcpy(incoming->getBuffer(), outgoing->getOutputBuffer(), frameLength);
			incoming->setLength(static_cast<NetworkMessage::MsgSize_t>(frameLength));
			incoming->setBufferPosition(HEADER_LENGTH);
			ASSERT_TRUE(codec->prepareInbound(receiver, *incoming));
			ASSERT_EQ(length, incoming->getUnreadBytes());
			EXPECT_EQ(0, std::memcmp(incoming->getBuffer() + incoming->getBufferPosition(), payload.data(), length));
		}
	}
}

TEST(ConnectionTransportTest, CompressionOnlyReplacesPayloadWithSmallerCompleteOutput) {
	z_stream stream {};
	ASSERT_EQ(Z_OK, deflateInit2(&stream, 6, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY));
	std::vector<char> scratch(NETWORKMESSAGE_MAXSIZE);

	// Incompressible maximum-size frames would grow; they must stay byte-for-byte unchanged.
	const auto noise = makeIncompressiblePayload(MAX_PROTOCOL_BODY_LENGTH);
	const auto noisy = std::make_unique<OutputMessage>();
	noisy->addBytes(noise.data(), noise.size());
	EXPECT_FALSE(Protocol::compressPayload(stream, scratch, *noisy));
	ASSERT_EQ(noise.size(), noisy->getLength());
	EXPECT_EQ(0, std::memcmp(noisy->getOutputBuffer(), noise.data(), noise.size()));

	// The stream is reset after the refused frame, so the next frame compresses and round-trips.
	std::vector<uint8_t> pattern(MAX_PROTOCOL_BODY_LENGTH);
	for (size_t index = 0; index < pattern.size(); ++index) {
		pattern[index] = static_cast<uint8_t>(index % 7);
	}
	const auto repetitive = std::make_unique<OutputMessage>();
	repetitive->addBytes(reinterpret_cast<const char*>(pattern.data()), pattern.size());
	ASSERT_TRUE(Protocol::compressPayload(stream, scratch, *repetitive));
	ASSERT_LT(repetitive->getLength(), pattern.size());
	EXPECT_TRUE(repetitive->isPlainPayload());

	z_stream inflater {};
	ASSERT_EQ(Z_OK, inflateInit2(&inflater, -15));
	std::vector<uint8_t> restored(pattern.size() + 1);
	inflater.next_in = repetitive->getOutputBuffer();
	inflater.avail_in = repetitive->getLength();
	inflater.next_out = restored.data();
	inflater.avail_out = static_cast<uInt>(restored.size());
	EXPECT_EQ(Z_STREAM_END, inflate(&inflater, Z_FINISH));
	ASSERT_EQ(pattern.size(), inflater.total_out);
	restored.resize(pattern.size());
	EXPECT_EQ(pattern, restored);
	EXPECT_EQ(Z_OK, inflateEnd(&inflater));

	// Messages whose transport header is already written are never replaced.
	const auto headered = std::make_unique<OutputMessage>();
	const std::vector<char> zeros(1024, 0);
	headered->addBytes(zeros.data(), zeros.size());
	headered->writeChecksum(0x01020304);
	EXPECT_FALSE(Protocol::compressPayload(stream, scratch, *headered));
	EXPECT_EQ(zeros.size() + CHECKSUM_LENGTH, headered->getLength());

	EXPECT_EQ(Z_OK, deflateEnd(&stream));
}
