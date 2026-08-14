#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/message/networkmessage.hpp"
#include "server/network/protocol/object_info_payload.hpp"

namespace {
	constexpr uint8_t SENTINEL = 0xA5;

	NetworkMessage makeRequest(std::span<const ObjectInfoPayload::RequestEntry> entries, bool trailing = false) {
		NetworkMessage msg;
		msg.addByte(static_cast<uint8_t>(entries.size()));
		for (const auto &entry : entries) {
			msg.add<uint16_t>(entry.id);
			msg.addByte(entry.data);
		}
		if (trailing) {
			msg.addByte(SENTINEL);
		}
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
		return msg;
	}
}

TEST(ObjectInfoPayloadTest, ReadsZeroOneAndMultipleEntriesAtTheExactBoundary) {
	const std::array fixtures {
		std::vector<ObjectInfoPayload::RequestEntry> {},
		std::vector { ObjectInfoPayload::RequestEntry { .id = 100, .data = 7 } },
		std::vector {
			ObjectInfoPayload::RequestEntry { .id = 100, .data = 7 },
			ObjectInfoPayload::RequestEntry { .id = 200, .data = 9 },
		},
	};

	for (const auto &expected : fixtures) {
		auto msg = makeRequest(expected);
		const auto decoded = ObjectInfoPayload::readRequest(msg);
		ASSERT_TRUE(decoded.has_value());
		ASSERT_EQ(decoded->size(), expected.size());
		for (size_t index = 0; index < expected.size(); ++index) {
			EXPECT_EQ((*decoded)[index].id, expected[index].id);
			EXPECT_EQ((*decoded)[index].data, expected[index].data);
		}
		EXPECT_FALSE(msg.canRead(1));
	}
}

TEST(ObjectInfoPayloadTest, RejectsMissingTruncatedAndTrailingBodiesWithoutConsuming) {
	NetworkMessage missing;
	const auto missingPosition = missing.getBufferPosition();
	EXPECT_FALSE(ObjectInfoPayload::readRequest(missing).has_value());
	EXPECT_EQ(missing.getBufferPosition(), missingPosition);

	NetworkMessage truncated;
	truncated.addByte(1);
	truncated.add<uint16_t>(100);
	truncated.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	const auto truncatedPosition = truncated.getBufferPosition();
	EXPECT_FALSE(ObjectInfoPayload::readRequest(truncated).has_value());
	EXPECT_EQ(truncated.getBufferPosition(), truncatedPosition);

	const std::array entries { ObjectInfoPayload::RequestEntry { .id = 100, .data = 7 } };
	auto trailing = makeRequest(entries, true);
	const auto trailingPosition = trailing.getBufferPosition();
	EXPECT_FALSE(ObjectInfoPayload::readRequest(trailing).has_value());
	EXPECT_EQ(trailing.getBufferPosition(), trailingPosition);
}

TEST(ObjectInfoPayloadTest, WritesZeroAndMultipleEntriesWithTheExactNextBoundary) {
	for (const auto &entries : std::array {
			 std::vector<ObjectInfoPayload::ResponseEntry> {},
			 std::vector {
				 ObjectInfoPayload::ResponseEntry { .id = 100, .data = 7, .name = "first" },
				 ObjectInfoPayload::ResponseEntry { .id = 200, .data = 9, .name = "second" },
			 },
		 }) {
		NetworkMessage msg;
		ASSERT_TRUE(ObjectInfoPayload::writeResponse(msg, entries));
		msg.addByte(SENTINEL);

		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
		EXPECT_EQ(msg.getByte(), ObjectInfoPayload::RESPONSE_OPCODE);
		ASSERT_EQ(msg.getByte(), entries.size());
		for (const auto &entry : entries) {
			EXPECT_EQ(msg.get<uint16_t>(), entry.id);
			EXPECT_EQ(msg.getByte(), entry.data);
			EXPECT_EQ(msg.getString(), entry.name);
		}
		EXPECT_EQ(msg.getByte(), SENTINEL);
		EXPECT_FALSE(msg.canRead(1));
	}
}

TEST(ObjectInfoPayloadTest, RejectsOversizedNamesAndSnapshotsWithoutPartialWrites) {
	for (const auto &entries : std::array {
			 std::vector { ObjectInfoPayload::ResponseEntry { .id = 1, .data = 0, .name = std::string(65536, 'x') } },
			 std::vector<ObjectInfoPayload::ResponseEntry>(
				 255,
				 ObjectInfoPayload::ResponseEntry { .id = 1, .data = 0, .name = std::string(256, 'x') }
			 ),
		 }) {
		NetworkMessage msg;
		msg.addByte(SENTINEL);
		const auto initialLength = msg.getLength();
		const auto initialPosition = msg.getBufferPosition();

		EXPECT_FALSE(ObjectInfoPayload::writeResponse(msg, entries));
		EXPECT_EQ(msg.getLength(), initialLength);
		EXPECT_EQ(msg.getBufferPosition(), initialPosition);
	}
}

TEST(ObjectInfoPayloadTest, RejectsMoreThanTheWireCountWithoutMutation) {
	const std::vector entries(
		256,
		ObjectInfoPayload::ResponseEntry { .id = 1, .data = 0, .name = "item" }
	);
	NetworkMessage msg;
	const auto initialPosition = msg.getBufferPosition();

	EXPECT_FALSE(ObjectInfoPayload::writeResponse(msg, entries));
	EXPECT_EQ(msg.getLength(), 0);
	EXPECT_EQ(msg.getBufferPosition(), initialPosition);
}
