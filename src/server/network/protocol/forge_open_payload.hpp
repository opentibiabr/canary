/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <limits>
	#include <utility>
	#include <vector>
#endif

namespace ForgeOpenPayload {
	static constexpr uint8_t OPCODE = 0x87;
	static constexpr size_t TIER_ENTRY_SIZE = sizeof(uint16_t) + sizeof(uint8_t) + sizeof(uint16_t);
	static constexpr size_t RECEIVER_ENTRY_SIZE = sizeof(uint16_t) + sizeof(uint16_t);
	static constexpr size_t FUSION_GROUP_HEADER_SIZE = sizeof(uint8_t);
	static constexpr size_t TRANSFER_GROUP_HEADER_SIZE = sizeof(uint16_t) * 2;
	static constexpr size_t FIXED_FIELDS_SIZE = sizeof(uint8_t) + sizeof(uint16_t) * 2 + sizeof(uint8_t) * 2;

	struct TierEntry {
		uint16_t itemId = 0;
		uint8_t tier = 0;
		uint16_t amount = 0;

		bool operator==(const TierEntry &) const = default;
	};

	struct ReceiverEntry {
		uint16_t itemId = 0;
		uint16_t amount = 0;

		bool operator==(const ReceiverEntry &) const = default;
	};

	using FusionGroup = std::array<TierEntry, 1>;
	using ConvergenceFusionGroup = std::vector<TierEntry>;

	struct TransferGroup {
		std::vector<TierEntry> senders;
		std::vector<ReceiverEntry> receivers;

		bool operator==(const TransferGroup &) const = default;
	};

	enum class DustLimitEncoding : uint8_t {
		UpgradeCount,
		LegacyCapacity,
	};

	class DustLimit final {
	public:
		[[nodiscard]] static constexpr DustLimit upgradeCount(uint8_t count) {
			return DustLimit(DustLimitEncoding::UpgradeCount, count);
		}

		[[nodiscard]] static constexpr DustLimit legacyCapacity(uint64_t capacity) {
			return DustLimit(
				DustLimitEncoding::LegacyCapacity,
				static_cast<uint16_t>(std::min<uint64_t>(capacity, std::numeric_limits<uint16_t>::max()))
			);
		}

		[[nodiscard]] constexpr DustLimitEncoding encoding() const {
			return wireEncoding;
		}

		[[nodiscard]] constexpr uint16_t value() const {
			return wireValue;
		}

		[[nodiscard]] constexpr size_t wireSize() const {
			return wireEncoding == DustLimitEncoding::UpgradeCount ? sizeof(uint8_t) : sizeof(uint16_t);
		}

	private:
		constexpr DustLimit(DustLimitEncoding encoding, uint16_t value) :
			wireEncoding(encoding), wireValue(value) { }

		DustLimitEncoding wireEncoding = DustLimitEncoding::UpgradeCount;
		uint16_t wireValue = 0;
	};

	struct Payload {
		std::vector<FusionGroup> fusionGroups;
		std::vector<ConvergenceFusionGroup> convergenceFusionGroups;
		std::vector<TransferGroup> transferGroups;
		std::vector<TransferGroup> convergenceTransferGroups;
		DustLimit dustLimit = DustLimit::upgradeCount(0);
	};

	[[nodiscard]] constexpr uint16_t saturatingAmount(uint16_t currentAmount, uint16_t addedAmount) {
		const auto total = static_cast<uint32_t>(currentAmount) + addedAmount;
		return static_cast<uint16_t>(std::min<uint32_t>(total, std::numeric_limits<uint16_t>::max()));
	}

	namespace detail {
		[[nodiscard]] inline bool canFit(const NetworkMessage &msg, size_t currentSize, size_t additionalSize) {
			if (additionalSize > std::numeric_limits<size_t>::max() - currentSize) {
				return false;
			}
			return msg.canAdd(currentSize + additionalSize);
		}

		inline void fitFusionGroups(const NetworkMessage &msg, const std::vector<FusionGroup> &source, std::vector<FusionGroup> &destination, size_t &serializedSize) {
			destination.reserve(std::min<size_t>(source.size(), std::numeric_limits<uint16_t>::max()));
			for (const auto &group : source) {
				if (destination.size() == std::numeric_limits<uint16_t>::max()
				    || !canFit(msg, serializedSize, FUSION_GROUP_HEADER_SIZE + TIER_ENTRY_SIZE)) {
					break;
				}

				destination.push_back(group);
				serializedSize += FUSION_GROUP_HEADER_SIZE + TIER_ENTRY_SIZE;
			}
		}

		inline void fitConvergenceFusionGroups(const NetworkMessage &msg, const std::vector<ConvergenceFusionGroup> &source, std::vector<ConvergenceFusionGroup> &destination, size_t &serializedSize) {
			destination.reserve(std::min<size_t>(source.size(), std::numeric_limits<uint16_t>::max()));
			for (const auto &sourceGroup : source) {
				if (destination.size() == std::numeric_limits<uint16_t>::max()) {
					break;
				}

				ConvergenceFusionGroup fittedGroup;
				fittedGroup.reserve(std::min<size_t>(sourceGroup.size(), std::numeric_limits<uint8_t>::max()));
				size_t fittedSize = serializedSize + FUSION_GROUP_HEADER_SIZE;
				bool reachedCapacity = false;
				for (const auto &entry : sourceGroup) {
					if (fittedGroup.size() == std::numeric_limits<uint8_t>::max()) {
						break;
					}
					if (!canFit(msg, fittedSize, TIER_ENTRY_SIZE)) {
						reachedCapacity = true;
						break;
					}

					fittedGroup.push_back(entry);
					fittedSize += TIER_ENTRY_SIZE;
				}

				if (fittedGroup.empty()) {
					if (reachedCapacity) {
						break;
					}
					continue;
				}

				destination.push_back(std::move(fittedGroup));
				serializedSize = fittedSize;
				if (reachedCapacity) {
					break;
				}
			}
		}

		inline void fitTransferGroups(const NetworkMessage &msg, const std::vector<TransferGroup> &source, std::vector<TransferGroup> &destination, size_t &serializedSize) {
			destination.reserve(std::min<size_t>(source.size(), std::numeric_limits<uint8_t>::max()));
			for (const auto &sourceGroup : source) {
				if (destination.size() == std::numeric_limits<uint8_t>::max()) {
					break;
				}
				if (sourceGroup.senders.empty() && sourceGroup.receivers.empty()) {
					continue;
				}

				TransferGroup fittedGroup;
				fittedGroup.senders.reserve(std::min<size_t>(sourceGroup.senders.size(), std::numeric_limits<uint16_t>::max()));
				fittedGroup.receivers.reserve(std::min<size_t>(sourceGroup.receivers.size(), std::numeric_limits<uint16_t>::max()));
				size_t fittedSize = serializedSize + TRANSFER_GROUP_HEADER_SIZE;
				bool reachedCapacity = false;
				for (const auto &entry : sourceGroup.senders) {
					if (fittedGroup.senders.size() == std::numeric_limits<uint16_t>::max()) {
						break;
					}
					if (!canFit(msg, fittedSize, TIER_ENTRY_SIZE)) {
						reachedCapacity = true;
						break;
					}

					fittedGroup.senders.push_back(entry);
					fittedSize += TIER_ENTRY_SIZE;
				}

				if (sourceGroup.senders.empty() || !fittedGroup.senders.empty()) {
					for (const auto &entry : sourceGroup.receivers) {
						if (fittedGroup.receivers.size() == std::numeric_limits<uint16_t>::max()) {
							break;
						}
						if (!canFit(msg, fittedSize, RECEIVER_ENTRY_SIZE)) {
							reachedCapacity = true;
							break;
						}

						fittedGroup.receivers.push_back(entry);
						fittedSize += RECEIVER_ENTRY_SIZE;
					}
				}

				if (fittedGroup.senders.empty() && fittedGroup.receivers.empty()) {
					break;
				}

				destination.push_back(std::move(fittedGroup));
				serializedSize = fittedSize;
				if (reachedCapacity) {
					break;
				}
			}
		}

		inline void writeFusionGroups(NetworkMessage &msg, const std::vector<FusionGroup> &groups) {
			msg.add<uint16_t>(static_cast<uint16_t>(groups.size()));
			for (const auto &group : groups) {
				msg.addByte(static_cast<uint8_t>(group.size()));
				const auto &entry = group.front();
				msg.add<uint16_t>(entry.itemId);
				msg.addByte(entry.tier);
				msg.add<uint16_t>(entry.amount);
			}
		}

		inline void writeConvergenceFusionGroups(NetworkMessage &msg, const std::vector<ConvergenceFusionGroup> &groups) {
			msg.add<uint16_t>(static_cast<uint16_t>(groups.size()));
			for (const auto &group : groups) {
				msg.addByte(static_cast<uint8_t>(group.size()));
				for (const auto &entry : group) {
					msg.add<uint16_t>(entry.itemId);
					msg.addByte(entry.tier);
					msg.add<uint16_t>(entry.amount);
				}
			}
		}

		inline void writeTransferGroups(NetworkMessage &msg, const std::vector<TransferGroup> &groups) {
			msg.addByte(static_cast<uint8_t>(groups.size()));
			for (const auto &group : groups) {
				msg.add<uint16_t>(static_cast<uint16_t>(group.senders.size()));
				for (const auto &entry : group.senders) {
					msg.add<uint16_t>(entry.itemId);
					msg.addByte(entry.tier);
					msg.add<uint16_t>(entry.amount);
				}

				msg.add<uint16_t>(static_cast<uint16_t>(group.receivers.size()));
				for (const auto &entry : group.receivers) {
					msg.add<uint16_t>(entry.itemId);
					msg.add<uint16_t>(entry.amount);
				}
			}
		}
	}

	[[nodiscard]] inline bool write(NetworkMessage &msg, const Payload &payload) {
		size_t serializedSize = FIXED_FIELDS_SIZE + payload.dustLimit.wireSize();
		if (!msg.canAdd(serializedSize)) {
			return false;
		}

		Payload fittedPayload;
		fittedPayload.dustLimit = payload.dustLimit;
		detail::fitFusionGroups(msg, payload.fusionGroups, fittedPayload.fusionGroups, serializedSize);
		detail::fitConvergenceFusionGroups(msg, payload.convergenceFusionGroups, fittedPayload.convergenceFusionGroups, serializedSize);
		detail::fitTransferGroups(msg, payload.transferGroups, fittedPayload.transferGroups, serializedSize);
		detail::fitTransferGroups(msg, payload.convergenceTransferGroups, fittedPayload.convergenceTransferGroups, serializedSize);
		if (!msg.canAdd(serializedSize)) {
			return false;
		}

		msg.addByte(OPCODE);
		detail::writeFusionGroups(msg, fittedPayload.fusionGroups);
		detail::writeConvergenceFusionGroups(msg, fittedPayload.convergenceFusionGroups);
		detail::writeTransferGroups(msg, fittedPayload.transferGroups);
		detail::writeTransferGroups(msg, fittedPayload.convergenceTransferGroups);
		if (fittedPayload.dustLimit.encoding() == DustLimitEncoding::UpgradeCount) {
			msg.addByte(static_cast<uint8_t>(fittedPayload.dustLimit.value()));
		} else {
			msg.add<uint16_t>(fittedPayload.dustLimit.value());
		}
		return true;
	}
}
