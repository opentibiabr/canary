/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "server/network/protocol/login_world_profile_payload.hpp"

#include "server/network/message/networkmessage.hpp"
#include "server/network/protocol/protocol_profile.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <limits>
	#include <string>
#endif

namespace {
	[[nodiscard]] bool supportsExpertPvpControls(const ProtocolProfile* profile) {
		return profile && profile->hasFeature(ProtocolFeature::ExpertPvpModeByte);
	}

	[[nodiscard]] bool usesModernWorldProfile(const LoginWorldProfilePayload::Context &context) {
		return context.profile
			&& context.profile->wireFamily == ClientWireFamily::CipsoftVanilla
			&& context.profile->hasFeature(ProtocolFeature::ModernLoginWorldProfile)
			&& !context.isOtc
			&& context.otcV8Version == 0;
	}

	[[nodiscard]] uint8_t getClientWorldType(WorldType_t worldType, bool expertPvpEnabled) {
		// Expert PvP uses the client's proven Open PvP profile. There is no
		// evidenced fourth value for Expert PvP in this login field.
		if (expertPvpEnabled && worldType == WORLD_TYPE_PVP) {
			return 0;
		}

		switch (worldType) {
			case WORLD_TYPE_NO_PVP:
				return 1; // Optional PvP
			case WORLD_TYPE_PVP_ENFORCED:
				return 2; // Hardcore PvP
			case WORLD_TYPE_PVP:
			default:
				return 0; // Open PvP
		}
	}
}

LoginWorldProfilePayload::Result LoginWorldProfilePayload::writeLoginSuccess(NetworkMessage &msg, const Context &context) {
	Result result;
	if (!context.profile) {
		return result;
	}

	const uint16_t clientVersion = context.profile->clientVersion;
	msg.addByte(clientVersion >= 980 ? 0x17 : 0x0A);
	msg.add<uint32_t>(context.playerId);
	msg.add<uint16_t>(context.serverBeat);

	if (clientVersion >= 981 && context.profile->hasFeature(ProtocolFeature::LoginSpeedFormula)) {
		msg.addDouble(context.speedA, 3);
		msg.addDouble(context.speedB, 3);
		msg.addDouble(context.speedC, 3);
	}

	const bool oldProtocol = context.profile->hasFeature(ProtocolFeature::OldProtocolCompat);
	const bool hasInlineBugReportFlag = oldProtocol
		&& (clientVersion >= 1054 || context.profile->hasFeature(ProtocolFeature::InlineLoginBugReportFlag));
	if (hasInlineBugReportFlag) {
		msg.addByte(context.inlineBugReportAllowed ? 0x01 : 0x00);
	}

	const bool expertPvpControlsEnabled = context.expertPvpEnabled && supportsExpertPvpControls(context.profile);
	if (clientVersion >= 1054) {
		msg.addByte(expertPvpControlsEnabled ? 0x01 : 0x00);
	}
	if (clientVersion >= 1058) {
		msg.addByte(expertPvpControlsEnabled ? 0x01 : 0x00);
	}

	if (clientVersion < 1080) {
		return result;
	}

	msg.addString(std::string(context.storeImagesUrl));
	result.usesModernWorldProfile = usesModernWorldProfile(context);
	if (result.usesModernWorldProfile) {
		const auto coinPackageSize = static_cast<uint8_t>(std::clamp<int32_t>(context.coinPackageSize, 0, std::numeric_limits<uint8_t>::max()));
		msg.addByte(coinPackageSize);
		msg.addByte(0); // Reactivate Accounts campaign ID; no campaign backend is configured.
		msg.addByte(getClientWorldType(context.worldType, context.expertPvpEnabled));

		result.sendExivaRestrictions = context.worldType == WORLD_TYPE_NO_PVP;
		return result;
	}

	const auto legacyCoinPackageSize = static_cast<uint16_t>(std::clamp<int32_t>(context.coinPackageSize, 0, std::numeric_limits<uint16_t>::max()));
	msg.add<uint16_t>(legacyCoinPackageSize);
	if (!oldProtocol) {
		result.sendExivaRestrictions = context.worldType == WORLD_TYPE_NO_PVP;
		msg.addByte(result.sendExivaRestrictions ? 0x01 : 0x00); // Exiva button enabled
	}

	return result;
}
