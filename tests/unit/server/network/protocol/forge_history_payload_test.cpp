#include "pch.hpp"

#include <gtest/gtest.h>

#include "server/network/protocol/forge_history_payload.hpp"

namespace {
	void rewind(NetworkMessage &msg) {
		msg.setBufferPosition(NetworkMessage::INITIAL_BUFFER_POSITION);
	}
}

TEST(ForgeHistoryPayloadTest, ReadsPaginationAndPreservesThePacketBoundary) {
	NetworkMessage msg;
	msg.add<uint16_t>(0x1234);
	msg.addByte(17);
	msg.addByte(0xFE);
	rewind(msg);

	const auto request = ForgeHistoryPayload::read(msg);

	ASSERT_TRUE(request);
	EXPECT_EQ(request->currentPage, 0x1234);
	EXPECT_EQ(request->entriesPerPage, 17);
	EXPECT_EQ(msg.getByte(), 0xFE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeHistoryPayloadTest, RejectsTruncatedAndZeroSizedPageRequests) {
	NetworkMessage truncated;
	truncated.add<uint16_t>(0x1234);
	rewind(truncated);
	const auto initialPosition = truncated.getBufferPosition();

	EXPECT_FALSE(ForgeHistoryPayload::read(truncated));
	EXPECT_EQ(truncated.getBufferPosition(), initialPosition);

	NetworkMessage zeroSizedPage;
	zeroSizedPage.add<uint16_t>(0);
	zeroSizedPage.addByte(0);
	rewind(zeroSizedPage);
	EXPECT_FALSE(ForgeHistoryPayload::read(zeroSizedPage));
}

TEST(ForgeHistoryPayloadTest, PaginatesNewestEntriesUsingTheRequestedSize) {
	const auto firstPage = ForgeHistoryPayload::paginate(20, 0, 7);
	EXPECT_EQ(firstPage.currentPage, 0);
	EXPECT_EQ(firstPage.totalPages, 3);
	EXPECT_EQ(firstPage.newestEntryOffset, 0);
	EXPECT_EQ(firstPage.entryCount, 7);

	const auto lastPage = ForgeHistoryPayload::paginate(20, 2, 7);
	EXPECT_EQ(lastPage.currentPage, 2);
	EXPECT_EQ(lastPage.totalPages, 3);
	EXPECT_EQ(lastPage.newestEntryOffset, 14);
	EXPECT_EQ(lastPage.entryCount, 6);
}

TEST(ForgeHistoryPayloadTest, SelectsRecordsNewestFirst) {
	constexpr std::array<uint8_t, 5> storedOldestFirst = { 10, 20, 30, 40, 50 };
	const auto page = ForgeHistoryPayload::paginate(storedOldestFirst.size(), 0, 3);
	std::array<uint8_t, 3> selected {};

	for (size_t offset = 0; offset < page.entryCount; ++offset) {
		selected[offset] = storedOldestFirst[storedOldestFirst.size() - 1 - page.newestEntryOffset - offset];
	}

	EXPECT_EQ(selected, (std::array<uint8_t, 3> { 50, 40, 30 }));
}

TEST(ForgeHistoryPayloadTest, ClampsOutOfRangeAndEmptyHistories) {
	const auto outOfRange = ForgeHistoryPayload::paginate(10, 15, 4);
	EXPECT_EQ(outOfRange.currentPage, 2);
	EXPECT_EQ(outOfRange.totalPages, 3);
	EXPECT_EQ(outOfRange.newestEntryOffset, 8);
	EXPECT_EQ(outOfRange.entryCount, 2);

	const auto empty = ForgeHistoryPayload::paginate(0, 42, 9);
	EXPECT_EQ(empty.currentPage, 0);
	EXPECT_EQ(empty.totalPages, 1);
	EXPECT_EQ(empty.newestEntryOffset, 0);
	EXPECT_EQ(empty.entryCount, 0);
}

TEST(ForgeHistoryPayloadTest, WritesZeroBasedResponseHeaderAndPreservesThePacketBoundary) {
	NetworkMessage msg;
	const ForgeHistoryPayload::Page page {
		.currentPage = 2,
		.totalPages = 4,
		.newestEntryOffset = 14,
		.entryCount = 7,
	};

	ForgeHistoryPayload::writeHeader(msg, page);
	msg.addByte(0xFE);
	rewind(msg);

	EXPECT_EQ(msg.getByte(), 0x88);
	EXPECT_EQ(msg.get<uint16_t>(), 2);
	EXPECT_EQ(msg.get<uint16_t>(), 4);
	EXPECT_EQ(msg.getByte(), 7);
	EXPECT_EQ(msg.getByte(), 0xFE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeHistoryPayloadTest, WritesEpochSecondsFromMillisecondStorageAndPreservesThePacketBoundary) {
	NetworkMessage msg;
	constexpr uint64_t storedMilliseconds = 1'754'529'600'999;
	constexpr uint32_t expectedSeconds = 1'754'529'600;

	ForgeHistoryPayload::writeTimestamp(msg, storedMilliseconds);
	msg.addByte(0xFE);
	rewind(msg);

	EXPECT_EQ(msg.get<uint32_t>(), expectedSeconds);
	EXPECT_EQ(msg.getByte(), 0xFE);
	EXPECT_FALSE(msg.canRead(1));
}

TEST(ForgeHistoryPayloadTest, ClampsTimestampSecondsToTheWireWidth) {
	NetworkMessage msg;
	constexpr uint64_t beyondUint32Seconds = (static_cast<uint64_t>(std::numeric_limits<uint32_t>::max()) + 1) * 1000;

	ForgeHistoryPayload::writeTimestamp(msg, beyondUint32Seconds);
	rewind(msg);

	EXPECT_EQ(msg.get<uint32_t>(), std::numeric_limits<uint32_t>::max());
}
